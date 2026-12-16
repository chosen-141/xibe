// The Agents panel (#156): rows, the selected agent's detail, the message
// box and the keys, rendered for real, plus the reducer's arms and the
// composer's ◆ chip. Set XIBE_SHOW_FRAMES=1 to print the frames.

#include "agtest.hpp"

#include "xibe/runtime/app/update.hpp"
#include "xibe/runtime/app/deps.hpp"
#include "xibe/runtime/model.hpp"
#include "xibe/runtime/view/panels.hpp"
#include "xibe/runtime/view/composer.hpp"
#include "xibe/runtime/panel/agents.hpp"
#include "xibe/runtime/view/look.hpp"
#include "xibe/runtime/view/thread/turn/turn.hpp"

#include <maya/widget/xibe/turn.hpp>

#include <maya/print.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace pn = xibe::ui::panel;
namespace aj = xibe::tools::agent_jobs;
using namespace xibe;
using namespace std::chrono_literals;

namespace {

store::Settings g_settings;

void install_stub_deps() {
    app::install_deps(app::Deps{
        .stream         = [](const maya::unlocked&, auto, auto) {},
        .save_thread    = [](const auto&) {},
        .delete_thread  = [](const auto&) {},
        .load_threads   = [] { return std::vector<Thread>{}; },
        .load_thread    = [](const auto&) -> std::optional<Thread> { return std::nullopt; },
        .load_settings  = [] { return g_settings; },
        .save_settings  = [](const store::Settings& x) { g_settings = x; },
        .new_thread_id  = [] { return ThreadId{}; },
        .title_from     = [](std::string_view t) { return std::string{t}; },
        .auth           = auth::AuthHeader{auth::ApiKeyHeader{std::string{}}},
    });
}

bool has(const std::string& s, std::string_view n) { return s.find(n) != std::string::npos; }

std::string frame(const Model& m, int w = 100) {
    auto out = maya::render_to_string(ui::agents_panel(m), w);
    if (std::getenv("XIBE_SHOW_FRAMES")) std::printf("%s\n\n", out.c_str());
    return out;
}

std::vector<aj::Info> sample() {
    const auto now = std::chrono::steady_clock::now();
    std::vector<aj::Info> v;
    aj::Info a;
    a.id = "sa-1b1a8"; a.agent_type = "explorer"; a.title = "Map the auth flow";
    a.model = "claude-sonnet-4-5"; a.background = true; a.state = aj::State::Running;
    a.started = now - 133s;
    a.feed = "\xe2\x97\x86 explorer \xc2\xb7 turn 7/64 \xc2\xb7 14 tools \xc2\xb7 2m 13s\n"
             "  \xe2\x9c\x93 read src/auth/login.cpp\n"
             "\xee\x80\x9e" "The login flow starts in handle_login(), which\n"
             "checks the session cookie before the token.";
    ToolUse::Child c1; c1.id = "c1"; c1.name = "read";
    c1.args = nlohmann::json{{"path", "src/auth/login.cpp"}};
    c1.state = ToolUse::Child::State::Done; c1.ms = 180;
    ToolUse::Child c2; c2.id = "c2"; c2.name = "grep";
    c2.args = nlohmann::json{{"pattern", "refresh_token"}};
    c2.state = ToolUse::Child::State::Running;
    a.children = {c1, c2};
    a.notes = {aj::Note{aj::From::User, "also check the refresh path", true},
               aj::Note{aj::From::User, "and the logout handler", false}};
    v.push_back(a);

    aj::Info b;
    b.id = "sa-2c2b9"; b.agent_type = "coder"; b.title = "Fix the login test";
    b.state = aj::State::Running; b.started = now - 41s;
    v.push_back(b);

    aj::Info c;
    c.id = "sa-3d3ca"; c.agent_type = "reviewer"; c.title = "Review the diff";
    c.background = true; c.state = aj::State::Done;
    c.started = now - 400s; c.ended = now - 180s;
    c.report = "Subagent report (reviewer, 9 turns):\noutcome: complete\n"
               "session_id: sa-3d3ca\n\nNo blocking issues. Two nits in auth.cpp.";
    v.push_back(c);
    return v;
}

Model open_with(std::vector<aj::Info> agents) {
    Model m;
    auto [m1, c1] = app::update(std::move(m), Msg{AgentsChanged{std::move(agents)}});
    auto [m2, c2] = app::update(std::move(m1), Msg{OpenAgents{}});
    return std::move(m2);
}

}  // namespace

TEST_CASE("agents panel: empty state says how to start one") {
    install_stub_deps();
    Model m = open_with({});
    const auto f = frame(m);
    CHECK(has(f, "Agents"));
    CHECK(has(f, "No agents yet"));
    CHECK(has(f, "in the background"));
    CHECK(has(f, "Esc"));
}

TEST_CASE("agents panel: rows, detail, message box") {
    install_stub_deps();
    Model m = open_with(sample());
    const auto* p = m.ui.panel.get<pn::Agents>();
    REQUIRE(p);
    CHECK(p->selected == "sa-1b1a8");   // the first background runner
    const auto f = frame(m);
    CHECK(has(f, "Agents \xc2\xb7 2 running"));
    CHECK(has(f, "RUNNING"));
    CHECK(has(f, "FINISHED"));
    CHECK(has(f, "explorer"));
    CHECK(has(f, "Map the auth flow"));
    CHECK(has(f, "\xe2\x86\x97 "));     // ↗ in the background
    CHECK(has(f, "1 queued"));
    CHECK(has(f, "turn 7/64"));
    CHECK(has(f, "claude-sonnet-4-5"));
    CHECK(has(f, "login.cpp"));
    CHECK(has(f, "checks the session cookie"));
    CHECK(has(f, "also check the refresh path"));
    CHECK(has(f, "delivered"));
    CHECK(has(f, "queued for its next step"));
    CHECK(has(f, "\xe2\x86\x92 explorer"));   // → explorer
    CHECK(has(f, "^X"));
    CHECK_FALSE(has(f, "^B"));             // already in the background
}

TEST_CASE("agents panel: an attached runner offers ^B, a finished one its report") {
    install_stub_deps();
    Model m = open_with(sample());
    auto [m1, c1] = app::update(std::move(m), Msg{AgentsMove{+1}});
    CHECK(m1.ui.panel.get<pn::Agents>()->selected == "sa-2c2b9");
    const auto f = frame(m1);
    CHECK(has(f, "^B"));
    CHECK(has(f, "starting"));
    auto [m2, c2] = app::update(std::move(m1), Msg{AgentsMove{+1}});
    CHECK(m2.ui.panel.get<pn::Agents>()->selected == "sa-3d3ca");
    const auto g = frame(m2);
    CHECK(has(g, "done"));
    CHECK(has(g, "No blocking issues"));
    CHECK_FALSE(has(g, "outcome:"));       // the header block isn't the report
    CHECK(has(g, "follow up"));
    CHECK_FALSE(has(g, "^X"));
    auto [m3, c3] = app::update(std::move(m2), Msg{AgentsMove{+9}});
    CHECK(m3.ui.panel.get<pn::Agents>()->selected == "sa-3d3ca");   // clamped
}

TEST_CASE("agents panel: typing, sending and the two-press stop") {
    install_stub_deps();
    Model m = open_with(sample());
    for (char32_t ch : std::u32string{U"look é"}) {
        auto [n, c] = app::update(std::move(m), Msg{AgentsInput{ch}});
        m = std::move(n);
    }
    auto [m0, c0] = app::update(std::move(m), Msg{AgentsBackspace{}});
    CHECK(m0.ui.panel.get<pn::Agents>()->input == "look ");
    auto [m1, c1] = app::update(std::move(m0), Msg{AgentsPaste{"at\nthis"}});
    CHECK(m1.ui.panel.get<pn::Agents>()->input == "look at this");
    CHECK(has(frame(m1), "look at this"));
    auto [m2, c2] = app::update(std::move(m1), Msg{AgentsSend{}});
    CHECK(m2.ui.panel.get<pn::Agents>()->input.empty());
    CHECK_FALSE(c2.is_none());

    auto [m3, c3] = app::update(std::move(m2), Msg{AgentsStop{}});
    CHECK(m3.ui.panel.get<pn::Agents>()->confirm_stop);
    CHECK(c3.is_none());
    CHECK(has(frame(m3), "^X again to stop explorer"));
    auto [m4, c4] = app::update(std::move(m3), Msg{AgentsStop{}});
    CHECK_FALSE(m4.ui.panel.get<pn::Agents>()->confirm_stop);
    CHECK_FALSE(c4.is_none());

    auto [m5, c5] = app::update(std::move(m4), Msg{CloseAgents{}});
    CHECK_FALSE(m5.ui.panel.get<pn::Agents>());
}

TEST_CASE("agents panel: the selection follows its agent across snapshots") {
    install_stub_deps();
    Model m = open_with(sample());
    auto [m1, c1] = app::update(std::move(m), Msg{AgentsMove{+1}});
    auto agents = sample();
    agents.erase(agents.begin());   // the explorer rolled off
    auto [m2, c2] = app::update(std::move(m1), Msg{AgentsChanged{agents}});
    CHECK(m2.ui.panel.get<pn::Agents>()->selected == "sa-2c2b9");
    agents.erase(agents.begin());   // and the coder
    auto [m3, c3] = app::update(std::move(m2), Msg{AgentsChanged{agents}});
    CHECK(m3.ui.panel.get<pn::Agents>()->selected == "sa-3d3ca");
}

TEST_CASE("agents panel: narrow terminals keep the frame") {
    install_stub_deps();
    Model m = open_with(sample());
    for (int w : {60, 80, 140}) {
        const auto f = frame(m, w);
        CHECK(has(f, "explorer"));
        CHECK(has(f, "Esc"));
    }
}

TEST_CASE("agents: the composer's chip counts working agents and turns amber on a queued message") {
    install_stub_deps();
    Model m;
    CHECK(ui::composer_config(m).agents.empty());
    auto [m1, c1] = app::update(std::move(m), Msg{AgentsChanged{sample()}});
    const auto cfg = ui::composer_config(m1);
    CHECK(cfg.agents == "2 agents");
    CHECK(cfg.agents_color == maya::look::ink::warn);   // the explorer has an unread message
    const auto box = maya::render_to_string(maya::Composer{cfg}.build(), 100);
    if (std::getenv("XIBE_SHOW_FRAMES")) std::printf("%s\n", box.c_str());
    CHECK(has(box, "\xe2\x97\x86 2 agents"));
}

TEST_CASE("agents panel: an attached runner says the turn waits on it") {
    install_stub_deps();
    Model m = open_with(sample());
    auto [m1, c1] = app::update(std::move(m), Msg{AgentsMove{+1}});
    CHECK(has(frame(m1), "The turn is waiting on it"));
}

TEST_CASE("agents: a report lands as an Agent report card, not a user bubble") {
    install_stub_deps();
    Model m;
    Message u;
    u.role = Role::User;
    u.text = "[background] subagent sa-1b1a8 (explorer: Map the auth flow) finished after 3m 12s.\n"
             "The user messaged it while it ran:\n- also check the refresh path\n\n"
             "Subagent report (explorer, 9 turns):\noutcome: complete\nsession_id: sa-1b1a8\n\n"
             "Login starts in handle_login() (src/auth/login.cpp:42).\nRefresh is in token.cpp:88.\n"
             "l3\nl4\nl5\nl6\nl7";
    m.d.current.messages.push_back(u);
    const auto cfg = ui::turn_config(m.d.current.messages[0], 0, 1, m);
    CHECK(cfg.label == "Agent report");
    CHECK_FALSE(cfg.from_user);
    const auto out = maya::render_to_string(maya::Turn{cfg}.build(), 100);
    if (std::getenv("XIBE_SHOW_FRAMES")) std::printf("%s\n", out.c_str());
    CHECK(has(out, "subagent sa-1b1a8 (explorer: Map the auth flow) finished"));
    CHECK(has(out, "also check the refresh path"));
    CHECK(has(out, "handle_login()"));
    CHECK_FALSE(has(out, "outcome:"));
    CHECK_FALSE(has(out, "[background]"));
    CHECK(has(out, "2 more lines for the agent"));
}

TEST_CASE("agents: a report goes to the thread that started the agent") {
    install_stub_deps();
    g_settings.background_notify = "message";   // post it, don't start a turn
    Model m;
    m.d.persisted.background_notify = "message";
    m.d.current.id = ThreadId{"t-here"};
    auto [m1, c1] = app::update(std::move(m), Msg{BackgroundJobDone{
        "sa-1", "[background] subagent sa-1 (explorer: x) finished after 1s.\n\nok", true, "t-here"}});
    REQUIRE(m1.d.current.messages.size() == 1);
    CHECK(m1.d.current.messages[0].text.starts_with("[background] subagent sa-1"));

    // Started in another thread: parked for it, and the user is told.
    auto [m2, c2] = app::update(std::move(m1), Msg{BackgroundJobDone{
        "sa-2", "[background] subagent sa-2 (coder: y) finished after 1s.\n\nok", true, "t-other"}});
    CHECK(m2.d.current.messages.size() == 1);
    CHECK(m2.d.parked_agent_reports["t-other"].size() == 1);
    CHECK(has(m2.s.status, "waiting in another thread"));

    // "off" silences process exits, not the work the agent asked for.
    m2.d.persisted.background_notify = "off";
    auto [m3, c3] = app::update(std::move(m2), Msg{BackgroundJobDone{
        "sa-3", "[background] subagent sa-3 (coder: z) finished after 1s.\n\nok", true, ""}});
    CHECK(m3.d.current.messages.size() == 2);
}
