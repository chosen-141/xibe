#pragma once
// unrun_work — a final answer that calls work "working" when a program it
// needed was never found (#159: "node: not found", then "The game is complete
// and playable", and the bots could never fire).
//
// The agent loops (subagents and `xibe run`, the ACP turn loop) ask this of a
// final answer, once, and send the note back so the model rewrites it. The
// detection itself is pure and lives in domain/run_claims.hpp.

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "xibe/domain/conversation.hpp"

namespace xibe::tools {

// The [xibe] note for `answer`, given the run's messages from index `from`
// on; empty when the answer claims nothing or every program it needed ran.
[[nodiscard]] std::string unrun_work_note(const std::vector<Message>& messages,
                                          std::size_t from, std::string_view answer);

}  // namespace xibe::tools
