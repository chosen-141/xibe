#pragma once
// xibe::tools::script_tool — the `script` tool: the model runs a short Python
// program that calls xibe's read-only tools as functions, so a chain like
// "grep, read the top hits, count" is ONE turn whose only output is what the
// program prints, instead of several round trips whose intermediate results
// all land in context.
//
// HOW IT RUNS. `python3` under the SAME sandbox and posture as `shell`
// (util::confine_child: same workspace, network policy, masks, extra roots),
// supervised by the one loop every child goes through (util::run_child: idle
// and wall clocks, tree kill, cancel). The program reaches xibe over ONE
// private channel created for this call:
//   * sandboxed (claybin, Linux): a socketpair, one end landing on fd 3 in the
//     child through claybin's FdMap (XIBE_TOOL_FD=3);
//   * otherwise: a listening AF_UNIX socket in a fresh 0700 temp dir
//     (XIBE_TOOL_SOCK=<path>). The child is spawned by jaal like an
//     unconfined `shell`; run_child accepts ONE connection whose peer is this
//     user (and on Linux a process in the child's tree), then stops listening.
// Requests and replies are JSON lines:
//
//     -> {"tool": "<name>", "args": {...}}
//     <- {"ok": true|false, "text": "<output or error>"}
//
// THE GATE. Every bridged call is checked here (refusal()) and then run
// through tool::DynamicDispatch::execute_with, the dispatcher the model's own
// calls use (output budget, crash containment). Only native tools whose
// effects carry neither WriteFs nor Exec may be called, Net ones only when the
// sandbox gives the network to commands at all, and a few stateful or
// interactive tools are refused by name. The program itself can still write
// files, but only what the sandbox lets `shell` write: the script tool's own
// effects are {Exec}, so it is gated exactly like `shell`.

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include "xibe/tool/registry.hpp"

namespace xibe::tools::script_tool {

inline constexpr std::string_view kName = "script";
inline constexpr int              kMaxCalls = 200;
inline constexpr std::size_t      kStdoutCap = 30'000;
inline constexpr int              kDefaultTimeoutS = 60;
inline constexpr int              kMaxTimeoutS = 600;
inline constexpr std::size_t      kMaxCodeBytes = 100'000;

// The ToolDef, appended to the native registry.
[[nodiscard]] const ToolDef& def();

// The Python prelude that defines `tools` / `ToolError` and then runs the
// model's code (passed as argv[1]). Exposed for tests.
[[nodiscard]] std::string_view prelude() noexcept;

// Why `name` may not be called from a script; empty = allowed. `td` is the
// resolved tool (null = unknown). `net_allowed`: may scripts reach Net tools.
[[nodiscard]] std::string refusal(const ToolDef* td, std::string_view name, bool net_allowed);

// One script run's side of the protocol: parses a request line, enforces the
// call cap, hands (name, args) to `dispatch` and renders the reply line
// (without the trailing newline).
struct Bridge {
    std::function<ExecResult(const std::string& name, const nlohmann::json& args)> dispatch;
    int calls = 0;
    int max_calls = kMaxCalls;
    [[nodiscard]] std::string handle_line(std::string_view line);
};

// Keep `s` within `max` bytes: head and tail with a marker between.
[[nodiscard]] std::string cap_head_tail(std::string s, std::size_t max);

}  // namespace xibe::tools::script_tool
