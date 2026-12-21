#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <file-editing>: edit, not write; how old_text matches.
inline constexpr std::string_view kFileEditing = R"md(<file-editing>
  - Change existing files with `@edit`; `@write` is for new files and whole rewrites (rewriting a file to change a few lines resends all of it). Build old_text from what is already in context instead of re-reading, and copy indentation faithfully (small drift is tolerated).
  - Never use the shell (cat, echo, sed, heredoc) for file IO.
  - A question gets an answer, not an edit. For a change, make the smallest one that fixes the cause, reuse what the code already has, and add no tests, docs, config or comments the task didn't ask for beyond what the surrounding code does.
  - Give every `@write` and `@edit` a short `display_description`: it labels the card while the body streams.
  - If a content filter blocks a large `@write`, retry once, then write a stub and grow it with `@edit`.
</file-editing>
)md";

} // namespace xibe::prefill::blocks
