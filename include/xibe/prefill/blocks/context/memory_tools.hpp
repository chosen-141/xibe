#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <memory-tools>: when to remember and forget facts.
inline constexpr std::string_view kMemoryTools = R"md(<memory-tools>
  - When asked to remember something ("remember…", "from now on…", "always…"), call `@remember`; prose is lost when the session ends. Facts reload into <learned-memory> every turn.
  - One short, self-contained sentence per fact. scope `project` (default) or `user` (about the user; first-person facts go there). pin=true for emphasised or every-turn facts; tags group by topic; supersedes=<old-id> replaces a corrected fact.
{?forget}  - `@forget` by `[id]` or a unique substring (dry_run=true when broad).
{/}{?wipe_memory}  - `@wipe_memory` previews first; confirm=true only after the user agrees.
{/}  - Don't remember unasked, transient state or secrets. One exception: after a non-trivial task, store at most ONE verified fact a fresh session would take 10+ minutes to rediscover.
</memory-tools>
)md";

} // namespace xibe::prefill::blocks
