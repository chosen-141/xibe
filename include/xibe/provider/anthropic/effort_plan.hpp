#pragma once
// Per-message effort for the Anthropic wire: change how hard the model
// thinks from turn to turn without breaking the prompt cache.
//
// Anthropic renders the thinking configuration and the top-level
// output_config.effort into the prompt itself, so changing either between
// requests invalidates the cache ("treat any thinking or top-level effort
// change as invalidating the whole cache", thinking docs). Smart Mode moves
// effort every time a turn's size changes, so on a long thread each change
// re-billed the whole conversation at the cache-write price.
//
// The fix Anthropic documents (effort-per-message, beta
// mid-conversation-output-config-2026-07-01): keep the top-level value fixed
// for the conversation and carry each change as an empty role:"system"
// message with its own output_config.effort, placed after everything already
// sent. Everything before it stays byte-identical, so the cache holds.
//
// The plan is rebuilt on every request from the efforts stamped on each user
// turn (Message::turn_effort), so a later request reproduces the exact
// markers an earlier one sent. Pure: no clock, no globals.

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "xibe/domain/conversation.hpp"

namespace xibe::provider::anthropic {

struct EffortPlan {
    std::string top;                  // top-level output_config.effort, fixed per thread
    std::vector<std::string> before;  // per message: level to set just before it ("" = none)
    int changes = 0;                  // markers in `before`
};

// `current`: the effort this request is sent at ("" = off). `level` maps a
// stamped wire effort ("" = off) to the level this model accepts; it never
// returns empty (off becomes the model's lowest level, because thinking must
// stay adaptive for per-message effort to work).
[[nodiscard]] EffortPlan plan_effort(
    const std::vector<Message>& msgs, std::string_view current,
    const std::function<std::string(std::string_view)>& level);

// Whether any turn of this request asks for reasoning (a stamped or current
// non-empty effort). A thread that never reasons keeps the plain off wire.
[[nodiscard]] bool any_effort(const std::vector<Message>& msgs,
                              std::string_view current);

} // namespace xibe::provider::anthropic
