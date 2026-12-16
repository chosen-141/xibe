#pragma once
// Conversations kept OUT of the thread list (Ctrl+J): `xibe run --save`
// runs (threads/runs/) next to the subagent transcripts kept for editors
// (threads/subagents/). A headless run is a script's work, not a
// conversation you went through, so it never shows as one of your threads;
// `xibe run --resume` reads it back. The blob GC reads both directories and
// both age out with XIBE_THREADS_KEEP_DAYS like any thread.

#include <optional>
#include <string_view>

#include "xibe/domain/conversation.hpp"
#include "xibe/util/io.hpp"

namespace xibe::persistence {

// The directories under threads/ that hold threads kept out of the list.
inline constexpr std::string_view kSideThreadDirs[] = {"subagents", "runs"};

bool save_run_thread(Io, const Thread& t);
[[nodiscard]] std::optional<Thread> load_run_thread(Io, const ThreadId& id);
// The most recently saved run, for `xibe run --resume last`.
[[nodiscard]] std::optional<Thread> load_newest_run_thread(Io);

}  // namespace xibe::persistence
