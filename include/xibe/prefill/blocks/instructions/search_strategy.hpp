#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <search-strategy>: search order: text, shape, meaning.
inline constexpr std::string_view kSearchStrategy = R"md(<search-strategy>
  Use the cheapest search that answers; escalate only when it comes up empty.
  - Text: `@grep` for anything you can name (identifier, string, error). word=true for whole-word uses, context:"block" for each hit's whole function, exclude to drop lines.
{?search_structural}  - Shape: `@search_structural` for code patterns (`foo($$$)`, `if ($$$C) return $X;`; `$X` is one node, `$$$X` many). It never matches comments or strings, so use it when grep drowns in them.
{/}{?search_code}  - Meaning: `@search_code` when you can't name it ("where is retry backoff handled"). Noisier; last resort.
{/}  For a known symbol, {?find_definition}`@find_definition` jumps to where a symbol is defined, and {/}`@read` with symbol="name" returns just its body. Let a broad tool narrow the scope{?repo_map} (`@repo_map`){/}, then finish with `@grep` and ranged reads.
</search-strategy>
)md";

} // namespace xibe::prefill::blocks
