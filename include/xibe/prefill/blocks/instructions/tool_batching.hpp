#pragma once
// Prefill block: text the model is sent, as sent. Edit the prose here;
// compose.cpp decides when it is sent. No logic in this file. Tool names are
// marked (@name, {?tool}...{:}...{/}); see prefill/tool_mentions.hpp.

#include <string_view>

namespace xibe::prefill::blocks {

// <tool-batching>: independent tool calls in one message.
inline constexpr std::string_view kToolBatching = R"md(<tool-batching>
  - Each round-trip costs seconds. Put independent calls (no output feeds another) in ONE message, e.g. three reads and two greps at once; xibe runs safe ones in parallel and orders the rest. Sequence only on a real data dependency, not out of caution.
{?shell}  - Never batch waits: parallel waits run together and pile up as cancelled calls. A finished background job reports itself, so don't poll in a loop; to wait, make ONE call ({?process_poll}`@process_poll` on the background process with a large wait_ms{:}one `@shell`{/}) and decide again.
{/}</tool-batching>
)md";

} // namespace xibe::prefill::blocks
