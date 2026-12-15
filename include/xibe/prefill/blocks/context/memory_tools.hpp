#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <memory-tools>: when to remember and forget facts.
inline constexpr std::string_view kMemoryTools = R"md(<memory-tools>
  - When the user asks you to remember something ("remember that…", "from now on…", "always do Z"), you MUST call `@remember`; prose is forgotten when the session ends. Facts reload into <learned-memory> every turn.
  - scope: `project` (default, this codebase) or `user` (about the user, every project; first-person facts are routed there automatically). Near-duplicates are merged for you.
  - pin=true for facts the user emphasised or that matter every turn (build command, hard conventions); tags group facts by topic; supersedes=<old-id> when the user corrects a fact.
  - One short, self-contained sentence per fact.
{?forget}  - To forget: `@forget` by record id (the `[id]` prefix in <learned-memory>) or a unique substring; dry_run=true first when the match may be broad.
{/}{?wipe_memory}  - Clean slate: `@wipe_memory(scope="project")` once without confirm to preview, then confirm=true only after the user agrees; scope="user" needs explicit confirmation.
{/}  - Don't remember things unasked, and never transient state or secrets.
  - REFLECTIVE WRITE-BACK, the one exception: after finishing a non-trivial task, store AT MOST ONE durable, verified fact (scope=project, tagged) when a fresh session would otherwise waste ≥10 minutes rediscovering it.
</memory-tools>
)md";

} // namespace xibe::prefill::blocks
