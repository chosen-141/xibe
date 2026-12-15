#pragma once
// xibe run: one prompt through the subagent loop, no UI.
// Kept free of mcp headers so main.cpp can include it.

#include <chrono>
#include <functional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include <maya/runtime.hpp>
#include <nlohmann/json.hpp>

namespace xibe::tools {

// What a top-level run did, as it happens, for `xibe run --output-format
// stream-json`. Only the top-level run reports; nested subagents don't.
// Every callback runs on the run's own thread.
struct OneShotInit {             // before the first request
    std::string session_id;
    std::string model;
    std::vector<std::string> tools;   // names offered to the model
};
struct OneShotBlock {            // one content block of an assistant message
    enum class Kind { Thinking, Text, ToolUse };
    Kind kind = Kind::Text;
    std::string text;            // Thinking / Text
    std::string id;              // ToolUse
    std::string name;            // ToolUse
    nlohmann::json input = nlohmann::json::object();   // ToolUse
};
struct OneShotAssistant {        // one completed model reply
    std::string id;
    std::string model;
    std::string stop_reason;     // end_turn, tool_use, max_tokens, ...
    std::vector<OneShotBlock> content;
    long long input_tokens = 0;  // not counting cache reads/writes
    long long output_tokens = 0;
    long long cache_creation_input_tokens = 0;
    long long cache_read_input_tokens = 0;
};
struct OneShotToolResult {       // one settled tool call
    std::string tool_use_id;
    std::string name;
    std::string content;
    bool is_error = false;
};
struct OneShotObserver {
    std::function<void(const OneShotInit&)>       init;
    std::function<void(const OneShotAssistant&)>  assistant;
    std::function<void(const OneShotToolResult&)> tool_result;
};

struct OneShotOptions {
    std::string prompt;
    std::string agent_type;              // empty: general
    int max_turns = 0;                   // 0: the role's default
    std::chrono::seconds timeout{0};     // 0: the default wall clock
    std::stop_token cancel;              // stops the run (Ctrl-C, SIGTERM)
    bool read_only = false;              // no write/exec/net tools
    bool no_network = false;             // no net tools (shell net is the sandbox's job)
    std::string effort;                  // "": off; else low|medium|high|xhigh|max|auto
    bool events = false;                 // reasoning/text/turn lines on stderr
    std::string resume;                  // thread id to continue; "" for a new thread
    bool save = false;                   // save as a thread (always when resuming)
    const OneShotObserver* observer = nullptr;   // structured events; may be null
};

struct OneShotResult {
    enum class Status { Ok, Failed, TurnLimit, Timeout, ProviderError, Cancelled, Unavailable,
                        NotFound, ContextFull };
    Status      status = Status::Ok;
    std::string text;       // the model's last answer; may be partial on failure
    std::string error;      // why it didn't succeed; empty when Ok
    std::string agent;
    std::string model;
    int         turns = 0;
    int         tool_calls = 0;
    int         tool_errors = 0;
    long long   input_tokens = 0;    // summed over requests
    long long   output_tokens = 0;
    long long   last_input_tokens = 0;  // prompt size of the last request
    long long   context_window = 0;     // the model's window, 0 if unknown
    long long   cache_read_tokens = 0;      // part of input_tokens read from cache
    long long   cache_creation_tokens = 0;  // part of input_tokens written to cache
    long long   duration_ms = 0;
    long long   api_ms = 0;                 // time spent waiting on the model
    std::string thread_id;   // where the conversation was saved; "" if not
    std::string session_id;  // the run's thread id, saved or not; "" if it never started

    [[nodiscard]] bool ok() const noexcept { return status == Status::Ok; }
};

[[nodiscard]] OneShotResult run_one_shot(const maya::unlocked&, const OneShotOptions& opts);

// "ok", "failed", "turn_limit", ... for --json and messages.
[[nodiscard]] std::string_view status_name(OneShotResult::Status s) noexcept;

}  // namespace xibe::tools
