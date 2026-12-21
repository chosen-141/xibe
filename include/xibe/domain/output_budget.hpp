#pragma once
// fit_output_tokens — an output budget the window still has room for.
//
// Anthropic (Claude 3.7 and later) and OpenAI reject a request whose input
// plus max_tokens exceeds the context window, before reading it: "input
// length and `max_tokens` exceed context limit: 180000 + 64000 > 200000".
// xibe trims history to 95% of the window, so near the end of a long session
// the default output budget (the model's full 64k-128k) no longer fits and
// the turn died on a 400 that compaction never got a chance to fix.
//
// The estimate is bytes / 3.5, which runs a little either way, so the input
// counts 15% extra and 1% of the window stays free (OpenCode's margins). The
// budget never drops below 4096 (or the model's own cap, if smaller): a reply
// that small is still useful, and if even that doesn't fit, the overflow
// path learns the real window and trims.

#include <algorithm>

namespace xibe::output_budget {

[[nodiscard]] constexpr int fit_output_tokens(int max_tokens, int window, int input_est) noexcept {
    if (window <= 0 || input_est <= 0 || max_tokens <= 0) return max_tokens;
    const long long room = static_cast<long long>(window)
                         - static_cast<long long>(input_est) * 115 / 100
                         - window / 100;
    const int floor = std::min(max_tokens, 4096);
    if (room < floor) return floor;
    return room < max_tokens ? static_cast<int>(room) : max_tokens;
}

}  // namespace xibe::output_budget
