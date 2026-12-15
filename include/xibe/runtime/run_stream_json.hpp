#pragma once
// xibe run --output-format json|stream-json: the same JSON shapes Claude
// Code's headless mode (`claude -p --output-format …`) prints, so a script
// written for it reads xibe unchanged. Pure: event structs in, JSON out.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "xibe/tool/one_shot.hpp"

namespace xibe::run_cli {

enum class OutputFormat {
    Text,        // the answer only (default)
    XibeJson,    // --json: xibe's own object (status, exit_code, ...)
    Json,        // --output-format json: one Claude-style result object
    StreamJson,  // --output-format stream-json: one Claude-style line per event
};

// "text" | "json" | "stream-json" -> the format. nullopt otherwise.
[[nodiscard]] std::optional<OutputFormat> parse_output_format(std::string_view s);

// What the init event says beyond what the run reports.
struct InitContext {
    std::string cwd;
    std::string permission_mode = "bypassPermissions";
    struct Mcp { std::string name, status; };
    std::vector<Mcp> mcp_servers;
};

// {"type":"system","subtype":"init",...}
[[nodiscard]] nlohmann::json init_event(const tools::OneShotInit& ini, const InitContext& ctx);
// {"type":"assistant","message":{...},...}
[[nodiscard]] nlohmann::json assistant_event(std::string_view session_id,
                                             const tools::OneShotAssistant& a);
// {"type":"user","message":{"content":[{"type":"tool_result",...}]},...}
[[nodiscard]] nlohmann::json tool_result_event(std::string_view session_id,
                                               const tools::OneShotToolResult& t);
// {"type":"result","subtype":"success"|"error_max_turns"|"error_during_execution",...}
// The last line of stream-json, and the whole of json.
[[nodiscard]] nlohmann::json result_event(const tools::OneShotResult& r);

// One output line: compact JSON, invalid UTF-8 replaced, no trailing newline.
[[nodiscard]] std::string to_line(const nlohmann::json& j);

// --input-format stream-json: the user messages on stdin, one JSON object a
// line ({"type":"user","message":{"role":"user","content":"…" | [{"type":
// "text","text":"…"}]}}), joined into one prompt. Blank lines are skipped;
// non-user lines are ignored. nullopt on a line that isn't JSON.
[[nodiscard]] std::optional<std::string> prompt_from_stream_json(std::string_view input);

}  // namespace xibe::run_cli
