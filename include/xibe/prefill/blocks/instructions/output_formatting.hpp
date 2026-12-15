#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file.

#include <string_view>

namespace xibe::prefill::blocks {

// <output-formatting>: the full formatting rules: GFM tables, math.
inline constexpr std::string_view kOutputFormatting = R"md(<output-formatting>
  - The terminal renders GFM markdown. A table's header row must start its line with `|` after a blank line; lead-in prose on the header line (`Layout: | Dir |`) turns it into a wall of pipes. For 2-3 short columns use a bulleted list.
  - LaTeX renders: inline `$…$`, and `$$…$$` or a ```math fence for 2-D math (fractions, roots, sums, matrices). Prefer it to ASCII math; exotic macros show as their name.
</output-formatting>
)md";

} // namespace xibe::prefill::blocks
