// tool_prune_test — a long agent run clears its oldest tool outputs, keeps
// the newest and the calls themselves, and only when it frees enough.

#include <string>
#include <vector>

#include "agtest.hpp"

#include "xibe/domain/tool_prune.hpp"

using namespace xibe;
namespace tp = xibe::tool_prune;

namespace {

Message call(std::string name, std::string output) {
    Message a; a.role = Role::Assistant;
    ToolUse tc; tc.id = ToolCallId{"c"}; tc.name = ToolName{std::move(name)};
    ToolUse::Done d{}; d.output = std::move(output);
    tc.status = std::move(d);
    a.tool_calls.push_back(std::move(tc));
    return a;
}

}  // namespace

TEST_CASE("tool prune: the oldest outputs go, the newest stay") {
    std::vector<Message> msgs;
    for (int i = 0; i < 10; ++i)
        msgs.push_back(call("read", "file " + std::to_string(i) + "\n" + std::string(50 * 1024, 'x')));
    const auto r = tp::prune(msgs, /*protect=*/120 * 1024, /*min_free=*/1);
    CHECK(r.cleared > 0);
    CHECK(r.freed_bytes > 300 * 1024);
    const auto& first = msgs.front().tool_calls[0].output();
    CHECK(first.starts_with("file 0\n"));
    CHECK(first.ends_with(tp::kCleared));
    // The newest stay whole.
    CHECK(msgs.back().tool_calls[0].output().size() > 50 * 1024);
    CHECK(msgs[8].tool_calls[0].output().size() > 50 * 1024);

    // Again: nothing more to clear.
    CHECK(tp::prune(msgs, 120 * 1024, 1).cleared == 0);
}

TEST_CASE("tool prune: not worth it, nothing changes; skills are kept") {
    std::vector<Message> msgs;
    for (int i = 0; i < 4; ++i) msgs.push_back(call("read", std::string(10 * 1024, 'y')));
    CHECK(tp::prune(msgs, 8 * 1024).cleared == 0);   // frees < kMinFreeBytes
    for (const auto& m : msgs) CHECK(m.tool_calls[0].output().size() == 10 * 1024);

    std::vector<Message> sk;
    sk.push_back(call("skill", std::string(100 * 1024, 's')));
    sk.push_back(call("read", std::string(100 * 1024, 'r')));
    sk.push_back(call("read", std::string(10, 'n')));
    const auto r = tp::prune(sk, 1, 1);
    CHECK(r.cleared == 1);
    CHECK(sk[0].tool_calls[0].output().size() == 100 * 1024);
    CHECK(sk[1].tool_calls[0].output().ends_with(tp::kCleared));
}
