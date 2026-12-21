#pragma once
// bg_jobs — background jobs (process_start, or a `shell` call its soft
// timeout kept alive) report their end instead of being polled for.
//
// mcp-cpp asks the host's JobObserver to watch every session it starts
// (ExecRequest::on_end); the host's pump calls back once when the program
// ends. The observer files that report here, keyed by WHO started the job
// (CallContext::reader: empty for the main conversation, a subagent's run
// id inside one). The TUI drains the main conversation's reports through an
// always-on subscription (BackgroundJobDone); a subagent / `xibe run` loop
// drains its own at the top of each turn. A job the model already saw end
// (process_stop, a poll that reported the exit, an immediate exit) is
// forgotten and never reported.
//
// Implemented in mcp_tools_bridge.cpp, next to the provider it serves.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

#include <maya/runtime.hpp>

namespace mcp::tools { struct JobObserver; }

namespace xibe::tools::bg_jobs {

struct Done {
    std::string        id;        // "proc-N"
    std::string        command;
    std::optional<int> code;      // nullopt: the host couldn't say
    std::int64_t       elapsed_ms = 0;
    std::string        tail;      // newest output, ~2 KB
    std::string        reader;    // who started it (CallContext::reader)
    // A background subagent's report, already written for the model. Set:
    // format_notice returns it as is (id is the run's "sa-…").
    std::string        notice;
    // The thread that started a background subagent; empty otherwise.
    std::string        conversation;
};

// The observer handed to mcp-cpp (HostServices::job_observer).
[[nodiscard]] std::shared_ptr<::mcp::tools::JobObserver> make_observer();

// Block until `reader` has a report (or `stop`), then take them all.
[[nodiscard]] std::vector<Done> wait_take(const maya::unlocked& cap, std::stop_token stop,
                                          std::string_view reader);
// Take whatever `reader` has now; never blocks.
[[nodiscard]] std::vector<Done> take(const maya::unlocked& cap, std::string_view reader);

// Jobs `reader` started that it has not seen end: still running, or ended
// with the report not yet taken. A run about to finish checks this so it
// does not end on "tests pass" while the test run is still going.
struct Open {
    std::string id;
    std::string command;
    bool        ended = false;   // finished; the report is waiting in take()
};
[[nodiscard]] std::vector<Open> open_for(const maya::unlocked& cap, std::string_view reader);

// File a finished job's report for `d.reader` (a background subagent's
// end, which no observer watches).
void post(const maya::unlocked& cap, Done d);

// Test seam: file a report as the observer would for an adopted job.
void post_for_test(const maya::unlocked& cap, Done d);

// ── The notice the model reads (pure) ─────────────────────────────────
inline constexpr std::size_t kNoticeMaxBytes = 2048;
inline constexpr int         kNoticeMaxLines = 20;

namespace detail {
// Largest cut <= n that does not split a UTF-8 sequence.
[[nodiscard]] inline std::size_t utf8_floor(std::string_view s, std::size_t n) noexcept {
    if (n >= s.size()) return s.size();
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return n;
}
}  // namespace detail

// "[background] job proc-3 (`npm test`) exited with code 1 after 12.3s;
//  last 20 lines of output:\n…" — at most kNoticeMaxBytes, the output cut to
// its last kNoticeMaxLines lines and then to what fits (newest kept).
[[nodiscard]] inline std::string format_notice(std::string_view id, std::string_view command,
                                               std::optional<int> code,
                                               std::int64_t elapsed_ms,
                                               std::string_view tail) {
    std::string cmd{command.substr(0, detail::utf8_floor(command, 200))};
    if (cmd.size() < command.size()) cmd += "\xe2\x80\xa6";
    for (auto& c : cmd) if (c == '\n' || c == '\r') c = ' ';

    char secs[32];
    std::snprintf(secs, sizeof secs, "%.1fs", static_cast<double>(elapsed_ms) / 1000.0);

    std::string out = "[background] job " + std::string{id} + " (`" + cmd + "`) ";
    out += code ? "exited with code " + std::to_string(*code) : std::string{"ended (exit code unknown)"};
    out += " after ";
    out += secs;

    // Trailing newlines are not lines.
    while (!tail.empty() && (tail.back() == '\n' || tail.back() == '\r')) tail.remove_suffix(1);
    if (tail.empty()) {
        out += "; no output.";
        return out;
    }
    // Last N lines.
    std::size_t start = tail.size();
    int lines = 0;
    while (start > 0) {
        const auto nl = tail.rfind('\n', start - 1);
        ++lines;
        if (nl == std::string_view::npos) { start = 0; break; }
        if (lines == kNoticeMaxLines) { start = nl + 1; break; }
        start = nl;
    }
    std::string_view body = tail.substr(start);
    const std::string head = "; last " + std::to_string(std::min(lines, kNoticeMaxLines))
                           + " lines of output:\n";
    const std::string foot = "\n(full output: process_poll " + std::string{id} + ")";
    const std::size_t room = kNoticeMaxBytes > out.size() + head.size() + foot.size()
                           ? kNoticeMaxBytes - out.size() - head.size() - foot.size() : 0;
    if (body.size() > room) {
        std::size_t cut = body.size() - room;
        while (cut < body.size() && (static_cast<unsigned char>(body[cut]) & 0xC0) == 0x80) ++cut;
        body.remove_prefix(cut);
    }
    out += head;
    out += body;
    out += foot;
    if (out.size() > kNoticeMaxBytes) out.resize(detail::utf8_floor(out, kNoticeMaxBytes));
    return out;
}

[[nodiscard]] inline std::string format_notice(const Done& d) {
    if (!d.notice.empty()) return d.notice;
    return format_notice(d.id, d.command, d.code, d.elapsed_ms, d.tail);
}

}  // namespace xibe::tools::bg_jobs
