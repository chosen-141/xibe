#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <in-house-languages>: unknown DSLs: docs and real examples first.
inline constexpr std::string_view kInHouseLanguages = R"md(<in-house-languages>
  Never guess the syntax of an in-house DSL, config dialect or private framework from general knowledge. {?search_docs}Search the project docs, skills and remembered facts with `@search_docs` first{?skill} (a skill:// hit means an installed `@skill` covers it: load it){/}{:}Find its docs in the repo (README, docs/, a spec){/}, read any grammar or spec (.ebnf, .g4, .proto, SYNTAX.md), and copy the patterns of real files found with `@grep`/`@glob`.
</in-house-languages>
)md";

} // namespace xibe::prefill::blocks
