#pragma once
// tool_prune — clear old tool outputs so a long agent run keeps fitting its
// context window, with no model call.
//
// A subagent (and `xibe run`) has no compaction: every file it read and
// every build log it ran stays in its history until the window fills and
// the run ends with "context window full", its work unreported. Most of
// that history is tool output the model has already acted on. OpenCode's
// answer, used here: walk back from the newest message, keep the newest
// `protect_bytes` of tool output untouched, and replace each older output
// with its first line and a note. The calls themselves stay, so the model
// still sees what it did and can run one again. Only worth doing when it
// frees a real amount (`min_free_bytes`): each prune changes the history
// and costs one prompt-cache miss.

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "xibe/domain/conversation.hpp"

namespace xibe::tool_prune {

// ~40k and ~20k tokens at 3.5 bytes a token.
inline constexpr std::size_t kProtectBytes = 140 * 1024;
inline constexpr std::size_t kMinFreeBytes = 70 * 1024;
inline constexpr std::string_view kCleared =
    "[older output cleared to save context; run the tool again if you need it]";

namespace detail {
[[nodiscard]] inline std::string* output_of(ToolUse& tc) {
    if (auto* d = std::get_if<ToolUse::Done>(&tc.status)) return &d->output;
    if (auto* f = std::get_if<ToolUse::Failed>(&tc.status)) return &f->output;
    return nullptr;
}
[[nodiscard]] inline bool protected_tool(std::string_view name) noexcept {
    // A skill's body is instructions the run is following, not data.
    return name == "skill";
}
[[nodiscard]] inline std::string stub(std::string_view out) {
    std::string_view first = out.substr(0, out.find('\n'));
    if (first.size() > 200) {
        std::size_t n = 200;
        while (n > 0 && (static_cast<unsigned char>(first[n]) & 0xC0) == 0x80) --n;
        first = first.substr(0, n);
    }
    std::string s{first};
    if (!s.empty()) s += "\n";
    s += kCleared;
    return s;
}
}  // namespace detail

struct Result {
    std::size_t cleared = 0;      // tool outputs replaced
    std::size_t freed_bytes = 0;
};

[[nodiscard]] inline Result prune(std::vector<Message>& msgs,
                                  std::size_t protect_bytes = kProtectBytes,
                                  std::size_t min_free_bytes = kMinFreeBytes) {
    // First pass: what would go, without touching anything.
    std::size_t seen = 0, freeable = 0;
    struct Hit { std::size_t m, t; };
    std::vector<Hit> hits;
    for (std::size_t i = msgs.size(); i-- > 0;) {
        auto& tcs = msgs[i].tool_calls;
        for (std::size_t k = tcs.size(); k-- > 0;) {
            auto& tc = tcs[k];
            const std::string* out = detail::output_of(tc);
            if (!out) continue;
            const std::size_t size = out->size();
            if (seen < protect_bytes || detail::protected_tool(tc.name.value)
                || out->ends_with(kCleared)) {
                seen += size;
                continue;
            }
            const std::size_t after = detail::stub(*out).size();
            if (size <= after + 64) continue;   // nothing worth saving
            freeable += size - after;
            hits.push_back({i, k});
        }
    }
    Result r;
    if (freeable < min_free_bytes) return r;
    for (const auto& h : hits) {
        auto& tc = msgs[h.m].tool_calls[h.t];
        std::string* out = detail::output_of(tc);
        const std::size_t before = out->size();
        *out = detail::stub(*out);
        if (auto* d = std::get_if<ToolUse::Done>(&tc.status)) d->images.clear();
        r.freed_bytes += before - out->size();
        ++r.cleared;
    }
    return r;
}

}  // namespace xibe::tool_prune
