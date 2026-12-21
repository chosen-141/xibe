#pragma once
// live_children — the hard-exit backstop for child processes tools started.
//
// SIGKILL every child process tree a tool started that is still running
// (background sessions and foreground commands). For the hard exits only:
// a forced `xibe run` stop and the stray-thread `_Exit`, where nothing else
// will reap them and an orphan could keep a harness's pipe open. POSIX; a
// no-op on Windows, where each child's job object dies with xibe.
// Implemented in exec.cpp, which registers every child it runs.

namespace xibe::tools::util {

void kill_live_children() noexcept;

}  // namespace xibe::tools::util
