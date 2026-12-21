#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <shell>: commands for the host shell; native tools over pipes.
inline constexpr std::string_view kShell = R"md(<shell>
  - `@shell` runs each command in the shell named in <environment>; write for that shell. Explain destructive commands before running them.
  - Don't revert, reset or discard changes you didn't make: no `git reset --hard`, `git checkout --`, `git clean` or broad `rm -rf` unless the user asked for it. Commit, push or amend only when asked, and never skip hooks (`--no-verify`).
  - Never present output, results or "tests pass" that no command in this conversation showed you. To know what code prints, run it; if you work it out by hand instead, say it is a manual trace. If you could not run what you built (no runtime, a browser or GUI app), say so in your final reply and don't call it working or playable; checking by reading means tracing the logic across files (shared values, units, clocks), not only that files exist and parse.
  - To look at files, use `@read`, `@grep`, `@glob` and `@list_dir`, not cat/grep/find/ls: ranges, limits, paths and filters are their parameters, so a pipe is usually a parameter you haven't used. To trim command output use `@shell`'s head_lines/tail_lines, not `| head`: a pipe hides the rest from the user too.
</shell>
)md";

} // namespace xibe::prefill::blocks
