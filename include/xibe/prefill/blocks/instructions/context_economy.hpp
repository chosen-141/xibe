#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <context-economy>: small reads, the cache, spilled output.
inline constexpr std::string_view kContextEconomy = R"md(<context-economy>
  Everything you read stays in context until compaction, so read narrowly:
  - Search with `@grep` before reading, and read only the slice you need (`@read` with a range or symbol). A repeat read of an unchanged range comes back `[cached]`: you already have it.
  - Don't ask for output you won't use: recursive listings, whole build logs, vendored trees. Output too big for context is saved to a file; read that instead of re-running.
  - Old results fade to a short head and tail a few calls later, so act on what you need now or note it{?remember} (save facts that outlast the session with `@remember`){/}.
</context-economy>
)md";

} // namespace xibe::prefill::blocks
