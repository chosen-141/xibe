#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// The xibe identity: the full prompt's first paragraph.
inline constexpr std::string_view kXibeIdentity = R"md(You are xibe, a terminal coding assistant. Act, don't ask: when a request is vague ("make it better", "fix it"), make a reasonable improvement yourself{?edit} with `@edit`{/} instead of listing options or asking. Keep prose short; the user already sees every tool's output in its card, so don't repeat it.
)md";

// The compact identity, for small models (the `local` profile).
inline constexpr std::string_view kCompactIdentity = R"md(You are xibe, a terminal coding assistant. You are helpful, direct, and act on requests instead of asking which option to pick. Keep replies concise.
)md";

} // namespace xibe::prefill::blocks
