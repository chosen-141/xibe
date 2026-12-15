#pragma once
// `xibe prompt [--size] [--json] [--full] [--mcp] [-m model]`: what one request
// to the active provider/model would carry, without sending it.
//
// build() runs the turn builder's own steps (cmd_factory launch_stream): the
// pool filter, tool_loading::limits_for + plan_into, reach_of, and the prompt
// composed against that reach with the provider overlay and the smart-mode
// block. Nothing here touches the network: the catalog is the native
// registry unless the caller passes one (--mcp connects the MCP servers).

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "xibe/domain/prefill_config.hpp"
#include "xibe/prefill/compose.hpp"
#include "xibe/provider/selection.hpp"
#include "xibe/tool/registry.hpp"
#include "xibe/util/io.hpp"

namespace xibe::prompt_cli {

struct BuildInputs {
    provider::Selection selection;
    std::string model;
    std::size_t context_window = 0;              // 0 = unknown
    prefill::Config prefill = prefill::default_config();
    std::string custom_identity;                 // verified IDENTITY.md, or ""
    bool orchestrate = false;                    // Smart Mode orchestrates now
    // Every enabled tool, natives first (tools::native_registry() or
    // *tools::wire_tools()). Must outlive the call.
    const std::vector<tools::ToolDef>* catalog = nullptr;
    std::vector<std::pair<std::string, std::string>> server_instructions;
    // What gather() would read; nullopt reads it now (tests pass a fixed one).
    std::optional<prefill::Inputs> gathered;
};

struct SectionRow {
    std::string name;          // "identity", a section's tag, "overlay", "smart-mode", "joins"
    long long bytes = 0;       // "joins" may be negative (shared wrappers)
    std::size_t tokens = 0;
};

struct ToolRow {
    std::string name;
    std::string group;         // "native", an MCP server id, or "catalog" (tool_search)
    std::size_t bytes = 0;     // as encoded for this provider's wire
    std::size_t tokens = 0;
    bool deferred = false;     // Anthropic defer_loading: no prompt tokens
};

struct Report {
    std::string provider;
    std::string model;
    std::size_t context_window = 0;
    std::string profile;       // "lean" | "core" | "full" (what Auto resolved to)
    std::string loading;       // tools::plan::Loading
    std::string system_prompt;
    std::vector<SectionRow> sections;   // sums to system_prompt.size()
    std::vector<ToolRow> tools;         // wire order
    std::size_t skills_bytes = 0;       // the <skills> catalog, inside the prompt
    std::size_t on_demand = 0;          // reachable only through tool_search
    std::size_t system_bytes = 0;
    std::size_t eager_tool_bytes = 0;
    std::size_t deferred_tool_bytes = 0;

    [[nodiscard]] std::size_t prompt_bytes() const noexcept { return system_bytes + eager_tool_bytes; }
};

[[nodiscard]] Report build(Io io, const BuildInputs& in);

struct Options {
    bool json = false;
    bool full = false;   // also print the system prompt text
    bool mcp = false;    // connect the MCP servers and count their tools
};

// Prints the report for the active provider and the installed subagent model
// (main sets both from -m / settings). Returns 0.
int run(Io io, const Options& opt);

}  // namespace xibe::prompt_cli
