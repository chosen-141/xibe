// wire_tool_ids_test — replayed tool ids and names a strict provider takes,
// and the output budget that still fits the window.

#include <set>
#include <string>

#include "agtest.hpp"

#include "xibe/domain/output_budget.hpp"
#include "xibe/provider/wire/tool_ids.hpp"

namespace w = xibe::provider::wire;
using xibe::output_budget::fit_output_tokens;

TEST_CASE("tool ids: Anthropic gets [a-zA-Z0-9_-], its own ids untouched") {
    CHECK(w::anthropic_tool_id("toolu_01ABCdef-xyz") == "toolu_01ABCdef-xyz");
    CHECK(w::anthropic_tool_id("call_salvaged_3") == "call_salvaged_3");
    // Kimi's ids, kept in a thread that later talks to Claude.
    const auto k0 = w::anthropic_tool_id("functions.read:0");
    const auto k1 = w::anthropic_tool_id("functions.read:1");
    CHECK(k0 != k1);
    CHECK(k0 == w::anthropic_tool_id("functions.read:0"));   // call and result agree
    for (char c : k0)
        CHECK(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
               || c == '_' || c == '-'));
    CHECK(k0.size() <= 64);
    CHECK(w::anthropic_tool_id(std::string(200, 'a')).size() <= 64);
    CHECK_FALSE(w::anthropic_tool_id("").empty());
}

TEST_CASE("tool ids: Mistral gets exactly nine letters and digits") {
    CHECK(w::mistral_tool_id("aB3dE5gH9") == "aB3dE5gH9");
    std::set<std::string> seen;
    for (const char* id : {"call_abc123", "toolu_01ABCdef", "functions.read:0",
                           "functions.read:1", "call_salvaged_3", "x"}) {
        const auto m = w::mistral_tool_id(id);
        CHECK(m.size() == 9);
        for (char c : m)
            CHECK(((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')));
        CHECK(m == w::mistral_tool_id(id));
        seen.insert(m);
    }
    CHECK(seen.size() == 6);
}

TEST_CASE("tool names: an invented name is made sendable") {
    CHECK(w::safe_tool_name("read") == "read");
    CHECK(w::safe_tool_name("mcp__gh__list_prs") == "mcp__gh__list_prs");
    CHECK(w::safe_tool_name("functions.read") == "functions_read");
    CHECK(w::safe_tool_name("") == "unknown_tool");
    CHECK(w::safe_tool_name(std::string(100, 'x')).size() == 64);
}

TEST_CASE("output budget: untouched with room, fitted near a full window") {
    // Plenty of room: the model's own cap.
    CHECK(fit_output_tokens(64000, 200000, 100000) == 64000);
    // 180k in: 200k - 207k... no room left -> the floor.
    CHECK(fit_output_tokens(64000, 200000, 180000) == 4096);
    // 150k in: 200000 - 172500 - 2000 = 25500.
    CHECK(fit_output_tokens(64000, 200000, 150000) == 25500);
    // A model whose cap is under the floor keeps its cap.
    CHECK(fit_output_tokens(2048, 8192, 8000) == 2048);
    // Unknown window or estimate: unchanged.
    CHECK(fit_output_tokens(64000, 0, 150000) == 64000);
    CHECK(fit_output_tokens(64000, 200000, 0) == 64000);
}
