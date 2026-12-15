// background_jobs_test -- a background job's end reaches the model without
// polling: the notice is bounded, and the reducer delivers it per
// Settings::background_notify (idle "turn" starts a turn, idle "message"
// only appends, "off" drops) or, mid-turn, on the next tool result.

#include <chrono>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "agtest.hpp"

#include <nlohmann/json.hpp>

#include "xibe/runtime/app/deps.hpp"
#include "xibe/runtime/app/update.hpp"
#include "xibe/runtime/model.hpp"
#include "xibe/runtime/msg.hpp"
#include "xibe/store/store.hpp"
#include "xibe/tool/bg_jobs.hpp"

using namespace xibe;
namespace bg = xibe::tools::bg_jobs;

namespace {

void install_stub_deps() {
    app::install_deps(app::Deps{
        .stream        = [](const maya::unlocked&, provider::Request, provider::EventSink) {},
        .save_thread   = [](const Thread&) {},
        .delete_thread = [](const ThreadId&) {},
        .load_threads  = [] { return std::vector<Thread>{}; },
        .load_thread   = [](const ThreadId&) { return std::optional<Thread>{}; },
        .load_settings = [] { return store::Settings{}; },
        .save_settings = [](const store::Settings&) {},
        .new_thread_id = [] { return ThreadId{"t-bg"}; },
    });
}

Model idle_model(const char* mode) {
    Model m;
    m.d.current.id = ThreadId{"t-bg"};
    m.d.model_id   = ModelId{"claude-opus-4-5"};
    m.d.persisted.background_notify = mode;
    Message u; u.role = Role::User;      u.text = "start the server";
    Message a; a.role = Role::Assistant; a.text = "started proc-1";
    m.d.current.messages.push_back(std::move(u));
    m.d.current.messages.push_back(std::move(a));
    return m;
}

Model send(Model m, Msg msg) {
    return app::update(std::move(m), std::move(msg)).first;
}

const std::string kNotice = "[background] job proc-1 (`make`) exited with code 0 after 1.0s; no output.";

bool any_user_has(const Model& m, const std::string& s) {
    for (const auto& msg : m.d.current.messages)
        if (msg.role == Role::User && msg.text.find(s) != std::string::npos) return true;
    return false;
}

}  // namespace

// ── The notice ──────────────────────────────────────────────────────────

TEST_CASE("bg notice: names the job, the command, the code and the time") {
    const auto s = bg::format_notice("proc-3", "npm test", 1, 12'345, "a\nb\nFAIL\n");
    CHECK(s.starts_with("[background] job proc-3 (`npm test`) exited with code 1 after 12.3s"));
    CHECK(s.find("last 3 lines of output:\na\nb\nFAIL") != std::string::npos);
    CHECK(s.find("process_poll proc-3") != std::string::npos);
}

TEST_CASE("bg notice: unknown code, and no output") {
    const auto s = bg::format_notice("proc-9", "srv", std::nullopt, 500, "\n\n");
    CHECK(s.find("ended (exit code unknown) after 0.5s; no output.") != std::string::npos);
}

TEST_CASE("bg notice: keeps only the last 20 lines") {
    std::string tail;
    for (int i = 1; i <= 50; ++i) tail += "line" + std::to_string(i) + "\n";
    const auto s = bg::format_notice("proc-1", "x", 0, 0, tail);
    CHECK(s.find("last 20 lines") != std::string::npos);
    CHECK(s.find("line30\n") == std::string::npos);
    CHECK(s.find("line31\n") != std::string::npos);
    CHECK(s.find("line50") != std::string::npos);
}

TEST_CASE("bg notice: bounded at 2 KB, newest bytes kept, valid UTF-8 cut") {
    std::string tail(10'000, 'x');
    tail += "\xc3\xa9";   // é: a cut through it would be invalid
    tail.insert(5'000, "\xe2\x82\xac");
    tail += "END";
    const std::string cmd(500, 'c');
    const auto s = bg::format_notice("proc-1", cmd, 2, 0, tail);
    CHECK(s.size() <= bg::kNoticeMaxBytes);
    CHECK(s.find("\xc3\xa9" "END") != std::string::npos);
    // The command is shortened, never the header.
    CHECK(s.starts_with("[background] job proc-1 (`ccc"));
    // No stray continuation byte right after the header's newline.
    const auto nl = s.find('\n');
    REQUIRE(nl != std::string::npos);
    CHECK((static_cast<unsigned char>(s[nl + 1]) & 0xC0) != 0x80);
}

TEST_CASE("bg notice: a newline in the command does not break the header") {
    const auto s = bg::format_notice("proc-1", "a\nb", 0, 0, "");
    CHECK(s.find("(`a b`)") != std::string::npos);
}

// ── The reducer ─────────────────────────────────────────────────────────

TEST_CASE("bg reducer: idle + \"turn\" sends the notice and starts a turn") {
    install_stub_deps();
    auto m = idle_model("turn");
    m.ui.composer.text = "half-typed draft";
    m = send(std::move(m), Msg{BackgroundJobDone{"proc-1", kNotice}});
    CHECK_FALSE(m.s.is_idle());
    CHECK(any_user_has(m, kNotice));
    CHECK(m.ui.composer.text == "half-typed draft");   // the user's draft survives
}

TEST_CASE("bg reducer: idle + \"message\" appends the notice and waits") {
    install_stub_deps();
    auto m = idle_model("message");
    const auto before = m.d.current.messages.size();
    m = send(std::move(m), Msg{BackgroundJobDone{"proc-1", kNotice}});
    CHECK(m.s.is_idle());
    REQUIRE(m.d.current.messages.size() == before + 1);
    CHECK(m.d.current.messages.back().role == Role::User);
    CHECK(m.d.current.messages.back().text == kNotice);
}

TEST_CASE("bg reducer: \"off\" drops the notice") {
    install_stub_deps();
    auto m = idle_model("off");
    const auto before = m.d.current.messages.size();
    m = send(std::move(m), Msg{BackgroundJobDone{"proc-1", kNotice}});
    CHECK(m.s.is_idle());
    CHECK(m.d.current.messages.size() == before);
    CHECK(m.d.pending_bg_notices.empty());
}

TEST_CASE("bg reducer: mid-turn, the notice rides the next tool result") {
    install_stub_deps();
    auto m = idle_model("turn");
    Message a;
    a.role = Role::Assistant;
    ToolUse rd;
    rd.id     = ToolCallId{"r1"};
    rd.name   = ToolName{"read"};
    rd.args   = nlohmann::json{{"path", "README.md"}};
    rd.status = ToolUse::Running{std::chrono::steady_clock::now()};
    a.tool_calls.push_back(std::move(rd));
    m.d.current.messages.push_back(std::move(a));
    m.s.phase = phase::ExecutingTool{phase::Active{}};
    const auto before = m.d.current.messages.size();

    m = send(std::move(m), Msg{BackgroundJobDone{"proc-1", kNotice}});
    // Not interrupted, not a message of its own: held.
    CHECK_FALSE(m.s.is_idle());
    CHECK(m.d.current.messages.size() == before);
    REQUIRE(m.d.pending_bg_notices.size() == 1);

    m = send(std::move(m), Msg{ToolExecOutput{ToolCallId{"r1"}, std::string{"file body"}}});
    CHECK(m.d.pending_bg_notices.empty());
    const ToolUse* got = nullptr;
    for (const auto& msg : m.d.current.messages)
        for (const auto& tc : msg.tool_calls)
            if (tc.id.value == "r1") got = &tc;
    REQUIRE(got != nullptr);
    REQUIRE(got->is_done());
    const auto& out = std::get<ToolUse::Done>(got->status).output;
    CHECK(out.starts_with(kNotice));
    CHECK(out.find("file body") != std::string::npos);
}

// ── The inbox (who started it decides who hears) ───────────────────────

TEST_CASE("bg inbox: a report goes only to the reader that started the job") {
    maya::thread_root([](const maya::unlocked& cap) {
        bg::post_for_test(cap, bg::Done{.id = "proc-7", .command = "c", .code = 0,
                                        .elapsed_ms = 1, .tail = "", .reader = "subagent:x:1"});
        CHECK(bg::take(cap, "").empty());
        const auto got = bg::take(cap, "subagent:x:1");
        REQUIRE(got.size() == 1);
        CHECK(got[0].id == "proc-7");
        CHECK(bg::take(cap, "subagent:x:1").empty());
    });
}
