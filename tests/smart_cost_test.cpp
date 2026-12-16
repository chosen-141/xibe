// smart_cost_test — Smart Mode routes to save money, counting the cache.
//
// The classifier picks a model by how hard a prompt LOOKS. A model's prompt
// cache is its own, so on a long conversation a "yes" sent to a cheaper
// model can cost several times what staying would: the cheap model writes
// the whole conversation into its cache first. These pin the arithmetic,
// the decision, and the route the wire actually takes.

#include "agtest.hpp"

#include "xibe/domain/catalog.hpp"
#include "xibe/domain/smart_cost.hpp"
#include "xibe/domain/smart_mode.hpp"
#include "xibe/runtime/app/cmd_factory.hpp"
#include "xibe/runtime/model.hpp"
#include "xibe/util/modelsdev.hpp"

#include <cmath>
#include <string>

namespace {

using namespace xibe;
namespace sm = xibe::smart;

// models.dev's Anthropic prices at the time of writing (USD per million).
ModelPrice opus()   { return {{4.0, 20.0, 0.20, 5.0}}; }
ModelPrice sonnet() { return {{2.0, 10.0, 0.10, 2.5}}; }
ModelPrice haiku()  {
    ModelPrice p{{0.1, 0.5, 0.01, 0.125}};
    p.tier_from = 100000;
    p.tier = {0.5, 2.5, 0.05, 0.625};
    return p;
}

bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

ModelInfo mi(const char* id) {
    ModelInfo m;
    m.id = ModelId{id};
    m.context_window = 1000000;
    m.supports_tools = true;
    return m;
}

// A session on Opus with Sonnet and Haiku pinned to the cheaper roles, one
// user message waiting, and the prices published.
Model session_with(const std::string& text) {
    set_catalog_price("claude-opus-5-5", opus());
    set_catalog_price("claude-sonnet-5-5", sonnet());
    set_catalog_price("claude-haiku-5-5", haiku());
    Model m;
    m.d.model_id = ModelId{"claude-opus-5-5"};
    m.d.available_models = {mi("claude-opus-5-5"), mi("claude-sonnet-5-5"),
                            mi("claude-haiku-5-5")};
    m.d.smart.enabled = true;
    m.d.smart.implementation.set = true;
    m.d.smart.implementation.model = "claude-sonnet-5-5";
    m.d.smart.utility.set = true;
    m.d.smart.utility.model = "claude-haiku-5-5";
    Message user;
    user.role = Role::User;
    user.text = text;
    m.d.current.messages.push_back(std::move(user));
    return m;
}

} // namespace

TEST_CASE("smart cost: one request reads what is warm and writes the rest") {
    const sm::TurnShape one{1, 0, 1000, 10};
    // 100k prompt, 80k warm: 80k read, 20k written, 1k out.
    const double usd = sm::turn_cost(opus(), one, 100000, 80000);
    CHECK(near(usd, (80000 * 0.20 + 20000 * 5.0 + 1000 * 20.0) / 1e6));
    // Cold, everything is written.
    CHECK(near(sm::turn_cost(opus(), one, 100000, 0),
               (100000 * 5.0 + 1000 * 20.0) / 1e6));
}

TEST_CASE("smart cost: later requests read what the earlier ones cached") {
    const sm::TurnShape two{2, 500, 100, 10};
    // 1st: 10k warm read, 100 out. 2nd: 10k read, 600 new written, 100 out.
    const double usd = sm::turn_cost(sonnet(), two, 10000, 10000);
    const double first  = 10000 * 0.10 + 100 * 10.0;
    const double second = 10000 * 0.10 + 600 * 2.5 + 100 * 10.0;
    CHECK(near(usd, (first + second) / 1e6));
}

TEST_CASE("smart cost: a long prompt is priced at the model's long-context tier") {
    const sm::TurnShape one{1, 0, 0, 10};
    CHECK(near(sm::turn_cost(haiku(), one, 50000, 0), 50000 * 0.125 / 1e6));
    CHECK(near(sm::turn_cost(haiku(), one, 150000, 0), 150000 * 0.625 / 1e6));
}

TEST_CASE("smart cost: a missing cache price means no discount, plain-input writes") {
    ModelPrice p{{1.0, 2.0, -1.0, -1.0}};
    const sm::TurnShape one{1, 0, 0, 10};
    CHECK(near(sm::turn_cost(p, one, 1000, 1000), 1000 * 1.0 / 1e6));
    CHECK(near(sm::turn_cost(p, one, 1000, 0), 1000 * 1.0 / 1e6));
}

TEST_CASE("smart cost: a short turn stays on the warm model of a long conversation") {
    // 150k warm on Opus; the classifier wants Sonnet for a "yes". Sonnet would
    // write all 150k into its cache: $0.375 before it says a word, against
    // Opus reading them for $0.03.
    const sm::TurnShape yes{2, 1500, 300, 30};
    const auto c = sm::price_route({"claude-opus-5-5", opus(), 150000},
                                   {"claude-sonnet-5-5", sonnet(), 0},
                                   yes, 150000, {});
    CHECK(c.stay_wins());
    CHECK(c.go > 5 * c.stay);
}

TEST_CASE("smart cost: with nothing cached, the cheaper model wins") {
    const sm::TurnShape s{3, 2500, 500, 60};
    const auto c = sm::price_route({"claude-opus-5-5", opus(), 0},
                                   {"claude-haiku-5-5", haiku(), 0}, s, 20000, {});
    CHECK_FALSE(c.stay_wins());
}

TEST_CASE("smart cost: a long cheap turn earns back the switch") {
    // Haiku is 20x cheaper to read and 40x cheaper to write than Opus. Over
    // a long, output-heavy turn on a small prompt, writing it once is worth it.
    const sm::TurnShape long_turn{10, 4000, 2000, 120};
    const auto c = sm::price_route({"claude-opus-5-5", opus(), 30000},
                                   {"claude-haiku-5-5", haiku(), 0},
                                   long_turn, 30000, {});
    CHECK_FALSE(c.stay_wins());
}

TEST_CASE("smart cost: a cache that lapses meanwhile makes the trip back dearer") {
    const sm::TurnShape s{3, 2500, 500, 60};
    sm::ReturnTrip fresh, lapsed;
    lapsed.expires = true;
    const auto a = sm::price_route({"o", opus(), 80000}, {"h", haiku(), 0}, s, 80000, fresh);
    const auto b = sm::price_route({"o", opus(), 80000}, {"h", haiku(), 0}, s, 80000, lapsed);
    CHECK(b.back > a.back);
    CHECK(b.go > a.go);
    CHECK(near(a.stay, b.stay));
}

TEST_CASE("smart cost: billed cost prices what the provider reported") {
    CHECK(near(sm::billed_cost(opus(), 1000, 1000, 2000, 3000, 400),
               (1000 * 4.0 + 2000 * 0.20 + 3000 * 5.0 + 400 * 20.0) / 1e6));
}

TEST_CASE("smart cost: dollars read at a useful precision") {
    CHECK(sm::format_usd(0.0004) == "<$0.001");
    CHECK(sm::format_usd(0.0312) == "$0.031");
    CHECK(sm::format_usd(0.42) == "$0.42");
    CHECK(sm::format_usd(12.345) == "$12.35");
}

TEST_CASE("smart routing: a 'yes' on a long warm thread stays on the main model") {
    Model m = session_with("yes");
    m.s.tokens_in = 150000;
    m.s.note_warm("claude-opus-5-5", 150000, m.now);
    const auto r = app::cmd::resolve_turn_routing(m);
    REQUIRE(r.orchestrate);
    CHECK(r.model == "claude-opus-5-5");
    CHECK(r.kept_warm);
    CHECK(r.cost_note.starts_with("kept claude-opus-5-5: 150k cached"));
    // The tier still scales effort down: staying costs no extra thinking.
    CHECK(r.cx.tier == sm::Complexity::Trivial);

    // The card says the same thing the wire does.
    const auto card = app::cmd::build_smart_routing_card(m);
    REQUIRE(card.has_value());
    CHECK(card->smart_route_model == "claude-opus-5-5");
    CHECK(card->smart_route_note.find("kept claude-opus-5-5") != std::string::npos);
}

TEST_CASE("smart routing: with the cache cold, the cheap model takes the turn") {
    Model m = session_with("yes");
    m.s.tokens_in = 150000;   // long, but nothing cached (idle past the TTL)
    const auto r = app::cmd::resolve_turn_routing(m);
    CHECK(r.model == "claude-haiku-5-5");
    CHECK_FALSE(r.kept_warm);
    CHECK(r.cost_note.find("on claude-opus-5-5") != std::string::npos);
    CHECK(r.baseline == "claude-opus-5-5");
}

TEST_CASE("smart routing: an expired cache counts as cold") {
    Model m = session_with("yes");
    m.s.tokens_in = 150000;
    m.s.note_warm("claude-opus-5-5", 150000, m.now - std::chrono::minutes{6});
    CHECK(app::cmd::resolve_turn_routing(m).model == "claude-haiku-5-5");
}

TEST_CASE("smart routing: never routes below the classifier's pick for cost") {
    // Warm on Haiku, a hard question: the Strategic model takes it anyway.
    Model m = session_with(
        "why does the scheduler deadlock when two workers steal from the same "
        "queue, and how should we redesign the ownership model to prevent it?");
    m.s.tokens_in = 150000;
    m.s.note_warm("claude-haiku-5-5", 150000, m.now);
    const auto r = app::cmd::resolve_turn_routing(m);
    CHECK(r.model == "claude-opus-5-5");
    CHECK_FALSE(r.kept_warm);
}

TEST_CASE("smart routing: a turn keeps its route for every tool round") {
    Model m = session_with("yes");
    const auto first = app::cmd::resolve_turn_routing(m);
    REQUIRE(first.model == "claude-haiku-5-5");
    // launch_stream records the turn; the cache then warms on Opus (say, a
    // subagent) and the next tool round re-resolves.
    m.s.smart_turn.user_msg = first.user_msg;
    m.s.smart_turn.model = first.model;
    m.s.smart_turn.effort = first.effort;
    m.s.smart_turn.role = first.role;
    m.s.smart_turn.tier = first.cx.tier;
    m.s.tokens_in = 150000;
    m.s.note_warm("claude-opus-5-5", 150000, m.now);
    const auto again = app::cmd::resolve_turn_routing(m);
    CHECK(again.model == "claude-haiku-5-5");
    CHECK(again.user_msg == first.user_msg);
}

TEST_CASE("smart routing: a cheap model that keeps failing hands the turn to the main model") {
    Model m = session_with("yes");
    const auto first = app::cmd::resolve_turn_routing(m);
    REQUIRE(first.model == "claude-haiku-5-5");
    m.s.smart_turn.user_msg = first.user_msg;
    m.s.smart_turn.model = first.model;
    m.s.smart_turn.effort = first.effort;
    m.s.smart_turn.role = first.role;
    m.s.smart_turn.tier = first.cx.tier;
    m.s.smart_turn.requests = 3;

    auto call = [](int n, ToolUse::Status st) {
        ToolUse tc;
        tc.id = ToolCallId{"c" + std::to_string(n)};
        tc.name = ToolName{"edit"};
        tc.args = nlohmann::json{{"path", "a.cpp"}, {"n", n}};
        tc.status = std::move(st);
        return tc;
    };
    Message a;
    a.role = Role::Assistant;
    a.tool_calls.push_back(call(1, ToolUse::Done{{}, {}, "ok"}));
    a.tool_calls.push_back(call(2, ToolUse::Failed{{}, {}, "old_text not found"}));
    a.tool_calls.push_back(call(3, ToolUse::Rejected{}));   // yours, not its failure
    a.tool_calls.push_back(call(4, ToolUse::Failed{{}, {}, "old_text not found"}));
    m.d.current.messages.push_back(a);
    // Two failures in a row: still working.
    CHECK(app::cmd::resolve_turn_routing(m).model == "claude-haiku-5-5");

    m.d.current.messages.back().tool_calls.push_back(
        call(5, ToolUse::Failed{{}, {}, "old_text not found"}));
    const auto r = app::cmd::resolve_turn_routing(m);
    CHECK(r.model == "claude-opus-5-5");
    CHECK(r.role == sm::ModelRole::Strategic);
    CHECK(r.handed_up == "3 tool calls failed in a row");
    CHECK(r.cost_note == "moved to claude-opus-5-5: 3 tool calls failed in a row");

    // Once moved, it stays moved and doesn't re-decide.
    m.s.smart_turn.handed_from = "claude-haiku-5-5";
    m.s.smart_turn.model = r.model;
    m.s.smart_turn.role = r.role;
    const auto after = app::cmd::resolve_turn_routing(m);
    CHECK(after.model == "claude-opus-5-5");
    CHECK(after.handed_up.empty());
    CHECK(after.cx.tier == sm::Complexity::Complex);
}

TEST_CASE("smart routing: the cheap model thinks at low, not off") {
    Model m = session_with("fix the typo in README");
    m.d.effort = Effort::Auto;   // the setting's default
    const auto r = app::cmd::resolve_turn_routing(m);
    REQUIRE(r.model == "claude-haiku-5-5");
    CHECK(r.cx.tier == sm::Complexity::Simple);
    CHECK(r.effort == Effort::Low);
    // You turned reasoning off: it stays off.
    m.d.effort = Effort::None;
    CHECK(app::cmd::resolve_turn_routing(m).effort == Effort::None);
    // A trivial turn never thinks.
    Model t = session_with("yes");
    t.d.effort = Effort::Auto;
    CHECK(app::cmd::resolve_turn_routing(t).effort == Effort::None);
}

TEST_CASE("smart routing: where effort is cached, an easy turn keeps the cached level") {
    // Opus 4.8 has no per-message effort: its top-level effort is part of
    // the cached prompt, so a lower effort would re-write the conversation.
    Model m;
    m.now = std::chrono::steady_clock::time_point{} + std::chrono::hours{2};
    m.d.model_id = ModelId{"claude-opus-4-8"};
    m.d.effort = Effort::High;
    m.d.available_models = {mi("claude-opus-4-8")};
    m.d.smart.enabled = true;
    Message u;
    u.role = Role::User;
    u.text = "rename foo to bar";
    m.d.current.messages.push_back(std::move(u));
    const std::string xhigh = "xhigh";
    m.s.tokens_in = 150000;
    m.s.note_warm("claude-opus-4-8", 150000, m.now, &xhigh);
    const auto r = app::cmd::resolve_turn_routing(m);
    REQUIRE(r.model == "claude-opus-4-8");
    CHECK(r.effort == Effort::Xhigh);
    CHECK(r.cost_note.find("effort xhigh kept: 150k cached at it") != std::string::npos);

    // Cold: nothing to keep, the turn's own level goes out.
    m.s.forget_warm();
    CHECK(app::cmd::resolve_turn_routing(m).effort != Effort::Xhigh);
}

TEST_CASE("smart routing: per-message effort needs no ratchet") {
    Model m = session_with("rename foo to bar");
    m.d.smart.utility.model = "claude-opus-5-5";
    m.d.smart.implementation.model = "claude-opus-5-5";
    const std::string max = "max";
    m.s.note_warm("claude-opus-5-5", 150000, m.now, &max);
    const auto r = app::cmd::resolve_turn_routing(m);
    REQUIRE(r.model == "claude-opus-5-5");
    CHECK(r.effort != Effort::Max);
    CHECK(r.cost_note.find("kept:") == std::string::npos);
}

TEST_CASE("smart routing: the warm table keeps the newest models and expires") {
    StreamState s;
    const auto t0 = std::chrono::steady_clock::time_point{} + std::chrono::hours{1};
    s.note_warm("a", 50000, t0);
    s.note_warm("b", 60000, t0);
    CHECK(s.warm_tokens("a", t0) == 50000);
    CHECK(s.warm_tokens("b", t0 + std::chrono::seconds{299}) == 60000);
    CHECK(s.warm_tokens("b", t0 + std::chrono::seconds{300}) == 0);
    // Touching keeps the size, moves the clock.
    s.note_warm("a", 0, t0 + std::chrono::seconds{200});
    CHECK(s.warm_tokens("a", t0 + std::chrono::seconds{400}) == 50000);
    // Too small to cache reads as cold.
    s.note_warm("tiny", 500, t0);
    CHECK(s.warm_tokens("tiny", t0) == 0);
    s.forget_warm();
    CHECK(s.warm_tokens("a", t0 + std::chrono::seconds{200}) == 0);
}

TEST_CASE("modelsdev parse: prices, with the first long-context tier") {
    const std::string doc = R"({
      "anthropic": {
        "id": "anthropic", "env": ["ANTHROPIC_API_KEY"], "api": "https://api.anthropic.com",
        "models": {
          "claude-haiku-5-5": {
            "reasoning": true,
            "cost": {"input": 0.1, "output": 0.5, "cache_read": 0.01, "cache_write": 0.125,
                     "tiers": [{"input": 1, "output": 5, "tier": {"type": "context", "size": 200000}},
                               {"input": 0.5, "output": 2.5, "cache_read": 0.05, "cache_write": 0.625,
                                "tier": {"type": "context", "size": 100000}}]}
          },
          "claude-free": {"reasoning": false, "cost": {"input": 0, "output": 0}},
          "claude-odd":  {"reasoning": false, "cost": {"input": "x", "output": 3}}
        }
      }
    })";
    CatalogBatch batch;
    CHECK(modelsdev::parse_into(doc, batch) == 3);
    const ModelPrice* haiku_p = nullptr;
    const ModelPrice* odd = nullptr;
    bool free_seen = false;
    for (const auto& [k, v] : batch.price.sets) {
        if (k.ends_with("claude-haiku-5-5")) haiku_p = &v;
        if (k.ends_with("claude-odd")) odd = &v;
        if (k.ends_with("claude-free")) free_seen = true;
    }
    REQUIRE(haiku_p != nullptr);
    CHECK(near(haiku_p->base.input, 0.1));
    CHECK(near(haiku_p->base.cache_write, 0.125));
    CHECK(haiku_p->tier_from == 100000);
    CHECK(near(haiku_p->tier.cache_read, 0.05));
    CHECK_FALSE(free_seen);   // a free model has no price to route by
    REQUIRE(odd != nullptr);   // a bad field costs that field, not the entry
    CHECK(near(odd->base.input, 0.0));
    CHECK(near(odd->base.output, 3.0));
    CHECK(odd->base.cache_read < 0.0);
}

TEST_CASE("a cheap turn that keeps failing moves up; one that is working stays") {
    using smart::TurnProgress;
    // A failed call now and then is normal work.
    CHECK(smart::needs_main_model(TurnProgress{.requests = 5, .calls = 6, .failed = 2,
                                               .fail_streak = 1}).empty());
    // Three failures in a row is a model that has lost the thread.
    CHECK(smart::needs_main_model(TurnProgress{.requests = 4, .calls = 4, .failed = 3,
                                               .fail_streak = 3})
          == "3 tool calls failed in a row");
    // Half of a long run failing, even with successes in between.
    CHECK(smart::needs_main_model(TurnProgress{.requests = 8, .calls = 8, .failed = 4,
                                               .fail_streak = 0})
          == "4 of 8 tool calls failed");
    CHECK(smart::needs_main_model(TurnProgress{.requests = 9, .calls = 9, .failed = 4}).empty());
    // Going in circles.
    CHECK(smart::needs_main_model(TurnProgress{.requests = 5, .calls = 5, .repeats = 3})
          == "repeated the same tool call 3 times");
    // The project's build/tests rejected its fixes twice running.
    CHECK(smart::needs_main_model(TurnProgress{.requests = 6, .calls = 6, .failed = 1,
                                               .check_fail_streak = 1}).empty());
    CHECK(smart::needs_main_model(TurnProgress{.requests = 6, .calls = 6, .failed = 2,
                                               .check_fail_streak = 2})
          == "build/tests failed 2 times after its edits");
    // A long turn that is working is not a reason: round count is no
    // better than chance at spotting a stuck model.
    CHECK(smart::needs_main_model(TurnProgress{.requests = 40, .calls = 39}).empty());
}

TEST_CASE("a check command is a build or test run, word for word") {
    for (auto c : {"cmake --build build -j8", "cd build && ctest -j6", "make -j8",
                   "cargo test --all", "go test ./...", "npm test", "npm run build",
                   "python -m pytest tests/", "pytest -x", "npx tsc --noEmit",
                   "./gradlew test", "dotnet test", "timeout 60 ninja -C build",
                   "env CI=1 npm test", "git pull && make", "CI=1 cargo test"}) {
        INFO("command = " << c);
        CHECK(smart::is_check_command(c));
    }
    for (auto c : {"ls -la", "git status", "cat Makefile", "cmake -S . -B build",
                   "grep -rn make src", "echo testing", "rg ctestfoo", "cat build.log | grep make",
                   "git log --grep pytest"}) {
        INFO("command = " << c);
        CHECK_FALSE(smart::is_check_command(c));
    }
}
