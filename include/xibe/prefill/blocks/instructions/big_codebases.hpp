#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <big-codebases>: repo_map first, then go direct.
inline constexpr std::string_view kBigCodebases = R"md(<big-codebases>
  In a large or unfamiliar repo, {?repo_map}start with `@repo_map` (`focus` = your task's keywords) instead of a dozen exploratory reads{:}map the layout with cheap listings and searches first{/}, then `@read` the exact ranges it points to.{?task} For work spanning several areas, run parallel `@task` explorers; each returns one condensed report.{/}
</big-codebases>
)md";

} // namespace xibe::prefill::blocks
