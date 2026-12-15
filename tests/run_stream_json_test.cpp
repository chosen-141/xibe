// run_stream_json_test — `xibe run --output-format json|stream-json` prints
// the same shapes as Claude Code's headless mode, so its scripts work as-is.

#include "agtest.hpp"

#include <string>

#include <nlohmann/json.hpp>

#include "xibe/runtime/run_stream_json.hpp"

using namespace xibe;
using namespace xibe::run_cli;
using json = nlohmann::json;
using Status = tools::OneShotResult::Status;

namespace {

tools::OneShotResult finished() {
    tools::OneShotResult r;
    r.status        = Status::Ok;
    r.text          = "All done.";
    r.model         = "claude-sonnet-4-5";
    r.turns         = 3;
    r.input_tokens  = 1000;   // includes the cache counts below
    r.output_tokens = 120;
    r.cache_read_tokens     = 600;
    r.cache_creation_tokens = 100;
    r.duration_ms   = 4200;
    r.api_ms        = 3900;
    r.session_id    = "0123456789abcdef";
    return r;
}

}  // namespace

TEST_CASE("run_stream_json: parse_output_format") {
    CHECK(parse_output_format("text") == OutputFormat::Text);
    CHECK(parse_output_format("json") == OutputFormat::Json);
    CHECK(parse_output_format("stream-json") == OutputFormat::StreamJson);
    CHECK(!parse_output_format("jsonl"));
    CHECK(!parse_output_format(""));
}

TEST_CASE("run_stream_json: init event") {
    tools::OneShotInit ini{.session_id = "abc", .model = "m1", .tools = {"read", "edit"}};
    InitContext ctx;
    ctx.cwd = "/work";
    ctx.mcp_servers.push_back({"github", "connected"});
    const json j = init_event(ini, ctx);
    CHECK(j["type"] == "system");
    CHECK(j["subtype"] == "init");
    CHECK(j["session_id"] == "abc");
    CHECK(j["cwd"] == "/work");
    CHECK(j["model"] == "m1");
    CHECK(j["tools"] == json::array({"read", "edit"}));
    CHECK(j["mcp_servers"].size() == 1);
    CHECK(j["mcp_servers"][0]["name"] == "github");
    CHECK(j["mcp_servers"][0]["status"] == "connected");
    CHECK(j["permissionMode"].is_string());
    CHECK(j["apiKeySource"] == "none");
    // Empty lists are arrays, not null.
    const json e = init_event({}, {});
    CHECK(e["tools"].is_array());
    CHECK(e["mcp_servers"].is_array());
}

TEST_CASE("run_stream_json: assistant event carries every block kind") {
    tools::OneShotAssistant a;
    a.id = "msg_1";
    a.model = "m1";
    a.stop_reason = "tool_use";
    a.content.push_back({.kind = tools::OneShotBlock::Kind::Thinking, .text = "hmm"});
    a.content.push_back({.kind = tools::OneShotBlock::Kind::Text, .text = "Reading it."});
    tools::OneShotBlock call;
    call.kind  = tools::OneShotBlock::Kind::ToolUse;
    call.id    = "toolu_1";
    call.name  = "read";
    call.input = {{"path", "a.cpp"}};
    a.content.push_back(call);
    a.input_tokens = 10; a.output_tokens = 20;
    a.cache_creation_input_tokens = 3; a.cache_read_input_tokens = 4;

    const json j = assistant_event("sess", a);
    CHECK(j["type"] == "assistant");
    CHECK(j["session_id"] == "sess");
    CHECK(j.contains("parent_tool_use_id"));
    CHECK(j["parent_tool_use_id"].is_null());
    const json& m = j["message"];
    CHECK(m["id"] == "msg_1");
    CHECK(m["type"] == "message");
    CHECK(m["role"] == "assistant");
    CHECK(m["model"] == "m1");
    CHECK(m["stop_reason"] == "tool_use");
    REQUIRE(m["content"].size() == 3);
    CHECK(m["content"][0] == json({{"type", "thinking"}, {"thinking", "hmm"}}));
    CHECK(m["content"][1] == json({{"type", "text"}, {"text", "Reading it."}}));
    CHECK(m["content"][2]["type"] == "tool_use");
    CHECK(m["content"][2]["id"] == "toolu_1");
    CHECK(m["content"][2]["name"] == "read");
    CHECK(m["content"][2]["input"] == json({{"path", "a.cpp"}}));
    CHECK(m["usage"]["input_tokens"] == 10);
    CHECK(m["usage"]["output_tokens"] == 20);
    CHECK(m["usage"]["cache_creation_input_tokens"] == 3);
    CHECK(m["usage"]["cache_read_input_tokens"] == 4);

    // A tool call whose args never parsed still has an object input.
    tools::OneShotAssistant b;
    tools::OneShotBlock bad;
    bad.kind = tools::OneShotBlock::Kind::ToolUse;
    bad.input = nullptr;
    b.content.push_back(bad);
    CHECK(assistant_event("s", b)["message"]["content"][0]["input"].is_object());
    CHECK(assistant_event("s", b)["message"]["stop_reason"].is_null());
}

TEST_CASE("run_stream_json: tool_result event") {
    const json j = tool_result_event("sess", {.tool_use_id = "toolu_1", .name = "read",
                                              .content = "file body", .is_error = false});
    CHECK(j["type"] == "user");
    CHECK(j["session_id"] == "sess");
    CHECK(j["parent_tool_use_id"].is_null());
    CHECK(j["message"]["role"] == "user");
    REQUIRE(j["message"]["content"].size() == 1);
    const json& c = j["message"]["content"][0];
    CHECK(c["type"] == "tool_result");
    CHECK(c["tool_use_id"] == "toolu_1");
    CHECK(c["content"] == "file body");
    CHECK(c["is_error"] == false);

    const json f = tool_result_event("s", {.tool_use_id = "t", .content = "no such file",
                                           .is_error = true});
    CHECK(f["message"]["content"][0]["is_error"] == true);
}

TEST_CASE("run_stream_json: json result on success") {
    const json j = result_event(finished());
    CHECK(j["type"] == "result");
    CHECK(j["subtype"] == "success");
    CHECK(j["is_error"] == false);
    CHECK(j["duration_ms"] == 4200);
    CHECK(j["duration_api_ms"] == 3900);
    CHECK(j["num_turns"] == 3);
    CHECK(j["result"] == "All done.");
    CHECK(j["session_id"] == "0123456789abcdef");
    CHECK(j["total_cost_usd"].is_number());
    // Claude's input_tokens is the uncached part only.
    CHECK(j["usage"]["input_tokens"] == 300);
    CHECK(j["usage"]["output_tokens"] == 120);
    CHECK(j["usage"]["cache_read_input_tokens"] == 600);
    CHECK(j["usage"]["cache_creation_input_tokens"] == 100);
    CHECK(j["modelUsage"].contains("claude-sonnet-4-5"));
    CHECK(!j.contains("errors"));
    // One compact line, so `| jq` and line readers both work.
    CHECK(to_line(j).find('\n') == std::string::npos);
    CHECK(json::parse(to_line(j)) == j);
}

TEST_CASE("run_stream_json: result subtypes for failures") {
    auto r = finished();
    r.status = Status::TurnLimit;
    r.error  = "hit the turn limit (40) before finishing";
    json j = result_event(r);
    CHECK(j["subtype"] == "error_max_turns");
    CHECK(j["is_error"] == true);
    CHECK(j["errors"] == json::array({r.error}));

    for (auto s : {Status::Failed, Status::Timeout, Status::ProviderError, Status::Cancelled,
                   Status::Unavailable, Status::NotFound, Status::ContextFull}) {
        r.status = s;
        j = result_event(r);
        CHECK(j["subtype"] == "error_during_execution");
        CHECK(j["is_error"] == true);
    }

    // Cache counts never push the fresh input negative.
    tools::OneShotResult odd;
    odd.input_tokens = 5;
    odd.cache_read_tokens = 10;
    CHECK(result_event(odd)["usage"]["input_tokens"] == 0);
    CHECK(result_event(odd)["modelUsage"].is_object());
}

TEST_CASE("run_stream_json: invalid UTF-8 doesn't throw") {
    tools::OneShotResult r;
    r.text = std::string("bad \xff byte");
    CHECK_NOTHROW((void)to_line(result_event(r)));
}

TEST_CASE("run_stream_json: --input-format stream-json") {
    const std::string in =
        R"({"type":"user","message":{"role":"user","content":"first"}})" "\n"
        "\n"
        R"({"type":"control","x":1})" "\n"
        R"({"type":"user","message":{"role":"user","content":[{"type":"text","text":"second"},{"type":"image"}]}})" "\n";
    const auto p = prompt_from_stream_json(in);
    REQUIRE(p);
    CHECK(*p == "first\n\nsecond");
    CHECK(!prompt_from_stream_json("not json\n"));
    CHECK(prompt_from_stream_json("") == std::string{});
}
