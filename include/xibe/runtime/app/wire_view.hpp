#pragma once
// wire_view.hpp — what a Thread looks like on the wire once compactions
// apply, and the request that makes a new one. Split out of cmd_factory.hpp
// (which drags in the whole Model) so the subagent loop can summarise its
// own run the same way /compact does. Implemented in cmd_factory.cpp.

#include <string>
#include <string_view>
#include <vector>

#include "xibe/domain/conversation.hpp"

namespace xibe::app::cmd {

// What the model actually sees on the next request: applies any
// Thread::CompactionRecord substitution (latest record's summary
// replaces messages[0..up_to_index) on the wire). Mirrors what
// launch_stream's normal-turn branch ships. Callers use this when
// they need to reason about the wire payload size or shape — the
// auto-compaction triggers in particular need to estimate the
// COMPACTED prefix, not the raw transcript, otherwise they re-fire
// immediately after every compaction.
[[nodiscard]] std::vector<Message> wire_messages_for(const Thread& t);

// The request that asks the model to summarise `t` for /compact: the wire
// view (trimmed to fit `context_max`) plus the default summarisation prompt.
[[nodiscard]] std::vector<Message> compaction_request_messages(const Thread& t,
                                                              int context_max);
// The summary text out of the model's reply (strips <summary> tags).
[[nodiscard]] std::string summary_from_reply(std::string_view reply);

}  // namespace xibe::app::cmd
