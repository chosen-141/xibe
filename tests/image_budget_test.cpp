// image_budget_test — the oldest images leave a big request in steps, the
// newest always go, and the transcript says what was left out.

#include <string>
#include <vector>

#include "agtest.hpp"

#include "xibe/domain/image_budget.hpp"

using namespace xibe;
namespace ib = xibe::image_budget;

namespace {

Message user_with_image(std::size_t bytes, char fill) {
    Message m; m.role = Role::User; m.text = "look";
    m.images.emplace_back("image/png", std::string(bytes, fill));
    return m;
}

Message tool_with_image(std::size_t bytes, char fill) {
    Message a; a.role = Role::Assistant;
    ToolUse tc; tc.id = ToolCallId{"r"}; tc.name = ToolName{"read"};
    ToolUse::Done d{}; d.output = "[image]";
    d.images.emplace_back("image/png", std::string(bytes, fill));
    tc.status = std::move(d);
    a.tool_calls.push_back(std::move(tc));
    return a;
}

std::size_t count_images(const std::vector<Message>& msgs) {
    std::size_t n = 0;
    for (const auto& m : msgs) {
        n += m.images.size();
        for (const auto& tc : m.tool_calls) n += tc.done_images().size();
    }
    return n;
}

}  // namespace

TEST_CASE("image budget: under the step nothing moves") {
    std::vector<Message> msgs;
    for (int i = 0; i < 39; ++i) msgs.push_back(tool_with_image(10, 'a'));
    const auto r = ib::fit(msgs);
    CHECK(r.dropped == 0);
    CHECK(count_images(msgs) == 39);
}

TEST_CASE("image budget: the cut moves 20 at a time and keeps the newest") {
    std::vector<Message> msgs;
    for (int i = 0; i < 45; ++i)
        msgs.push_back(i % 2 ? tool_with_image(10, static_cast<char>('a' + i % 26))
                             : user_with_image(10, static_cast<char>('a' + i % 26)));
    const auto r = ib::fit(msgs);
    CHECK(r.dropped == 20);
    CHECK(count_images(msgs) == 25);
    CHECK(msgs.front().images.empty());
    CHECK(msgs.front().text.find("left out") != std::string::npos);
    CHECK(msgs[1].tool_calls[0].output().find("read the file again") != std::string::npos);
    CHECK(!msgs.back().images.empty());

    // A stable cut: one more image doesn't move it.
    std::vector<Message> more;
    for (int i = 0; i < 46; ++i) more.push_back(tool_with_image(10, 'x'));
    CHECK(ib::fit(more).dropped == 20);
}

TEST_CASE("image budget: big images move it further, the newest still goes") {
    std::vector<Message> msgs;
    for (int i = 0; i < 10; ++i) msgs.push_back(tool_with_image(1000, 'z'));
    const auto r = ib::fit(msgs, ib::kKeep, ib::kStep, /*max_bytes=*/2500);
    CHECK(r.bytes <= 2500);
    CHECK(r.kept >= 1);
    CHECK(!msgs.back().tool_calls[0].done_images().empty());

    std::vector<Message> one;
    one.push_back(tool_with_image(5000, 'q'));
    CHECK(ib::fit(one, ib::kKeep, ib::kStep, 100).dropped == 0);
}

TEST_CASE("image budget: halving for a too-many-images retry") {
    std::vector<Message> msgs;
    for (int i = 0; i < 9; ++i) msgs.push_back(user_with_image(10, 'a'));
    (void)ib::fit(msgs, 9 / 2, 1, static_cast<std::size_t>(-1));
    CHECK(count_images(msgs) == 4);
}
