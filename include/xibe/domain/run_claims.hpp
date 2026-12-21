#pragma once
// run_claims — does a reply present a program run as something that happened?
//
// Issue #165: asked to check a shortlist's tie-break, the model wrote
// "output from a temporary script: ['J', 'L', 'K']" and said it matched.
// No script ran; the "output" was a hand trace, and a wrong one. The user
// can see there was no tool card; a parent agent or a `xibe run` grader
// reading only the final text cannot.
//
// The agent loop asks this of a final answer only when NO command ran in the
// run, and then only once: the model either runs it or says it traced it by
// hand. So this is tuned for precision -- a miss costs what it cost before,
// a false hit costs one extra turn. First-person past tense ("I ran"),
// "running it prints", an "Output:" label over a code block, "the temporary
// script printed", and a bare "all tests pass". Hypotheticals ("if I ran",
// "should pass", "once tests pass") don't count.
//
// Pure: ASCII case-folding, no regex, no IO.

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace xibe::run_claims {

namespace detail {

[[nodiscard]] inline std::string fold(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        else if (c == '\t' || c == '\r') c = ' ';
    // Curly apostrophe (U+2019) -> '
    for (std::size_t p; (p = out.find("\xe2\x80\x99")) != std::string::npos;)
        out.replace(p, 3, "'");
    return out;
}

// The prose of a reply: fenced code blocks removed, so a code comment
// ("# I ran this on 3.12") is never read as a claim.
[[nodiscard]] inline std::string prose_of(std::string_view s) {
    std::string out;
    bool in_fence = false;
    std::size_t i = 0;
    while (i <= s.size()) {
        std::size_t e = s.find('\n', i);
        if (e == std::string_view::npos) e = s.size();
        std::string_view line = s.substr(i, e - i);
        std::size_t k = line.find_first_not_of(" \t");
        const bool fence = k != std::string_view::npos
            && (line.substr(k).starts_with("```") || line.substr(k).starts_with("~~~"));
        if (fence) in_fence = !in_fence;
        else if (!in_fence) { out += line; out += '\n'; }
        i = e + 1;
    }
    return out;
}

[[nodiscard]] inline bool word_char(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '\'';
}

// `needle` at `at` with word boundaries on both sides.
[[nodiscard]] inline bool word_at(std::string_view h, std::size_t at, std::string_view needle) {
    if (h.substr(at, needle.size()) != needle) return false;
    if (at > 0 && word_char(h[at - 1])) return false;
    const std::size_t end = at + needle.size();
    return end >= h.size() || !word_char(h[end]);
}

// Any of `hints` within the `n` characters before `at`.
template <std::size_t N>
[[nodiscard]] inline bool hinted_before(std::string_view h, std::size_t at, std::size_t n,
                                        const std::array<std::string_view, N>& hints) {
    const std::size_t from = at > n ? at - n : 0;
    const std::string_view win = h.substr(from, at - from);
    for (auto w : hints) {
        for (std::size_t p = win.find(w); p != std::string_view::npos; p = win.find(w, p + 1))
            if (word_at(win, p, w)) return true;
    }
    return false;
}

template <std::size_t N>
[[nodiscard]] inline bool any_word_in(std::string_view h, std::size_t from, std::size_t n,
                                      const std::array<std::string_view, N>& words) {
    const std::string_view win = h.substr(std::min(from, h.size()), n);
    for (auto w : words)
        for (std::size_t p = win.find(w); p != std::string_view::npos; p = win.find(w, p + 1))
            if (word_at(win, p, w)) return true;
    return false;
}

inline constexpr std::array<std::string_view, 16> kOutputVerbs{
    "gives", "gave", "prints", "printed", "outputs", "output", "shows", "showed",
    "returns", "returned", "produces", "produced", "yields", "yielded", "displays", "displayed"};

inline constexpr std::array<std::string_view, 11> kHypothetical{
    "if", "when", "once", "until", "had", "would", "could", "should", "might",
    "may", "will"};

[[nodiscard]] inline std::string snippet(std::string_view h, std::size_t at, std::size_t len) {
    std::string s{h.substr(at, std::min<std::size_t>(len, 60))};
    if (const auto nl = s.find('\n'); nl != std::string::npos) s.resize(nl);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\n')) s.pop_back();
    return s;
}

}  // namespace detail

// The phrase that claims a run, or empty when the reply claims none.
[[nodiscard]] inline std::string claimed_run(std::string_view reply) {
    using namespace detail;
    const std::string p = fold(prose_of(reply));
    const std::string_view h = p;

    // 1. First person, past or perfect: "I ran", "we've executed".
    static constexpr std::array<std::string_view, 14> kFirst{
        "i ran", "we ran", "i executed", "we executed", "i've run", "i have run",
        "we've run", "we have run", "i've executed", "i have executed",
        "i just ran", "i re-ran", "i reran", "i've rerun"};
    for (auto w : kFirst)
        for (std::size_t at = h.find(w); at != std::string_view::npos; at = h.find(w, at + 1)) {
            if (!word_at(h, at, w)) continue;
            if (h.substr(at + w.size()).starts_with(" out of")) continue;   // "I ran out of time"
            if (hinted_before(h, at, 14, std::array<std::string_view, 5>{
                    "if", "when", "once", "had", "unless"}))
                continue;
            return snippet(h, at, 48);
        }

    // 2. "running it / this / the script ... prints X".
    for (std::size_t at = h.find("running "); at != std::string_view::npos;
         at = h.find("running ", at + 1)) {
        if (!word_at(h, at, "running")) continue;
        static constexpr std::array<std::string_view, 9> kObj{
            "it", "this", "that", "the script", "the code", "the snippet",
            "the function", "the program", "the test"};
        const std::string_view rest = h.substr(at + 8);
        bool obj = false;
        for (auto o : kObj)
            if (rest.starts_with(o) && (rest.size() == o.size() || !word_char(rest[o.size()])))
                obj = true;
        if (!obj) continue;
        if (hinted_before(h, at, 14, std::array<std::string_view, 6>{
                "if", "when", "try", "by", "before", "after"}))
            continue;
        if (any_word_in(h, at + 8, 48, kOutputVerbs)) return snippet(h, at, 56);
    }

    // 3. A scratch script that "printed" something.
    static constexpr std::array<std::string_view, 4> kScratch{
        "temporary script", "temp script", "scratch script", "throwaway script"};
    for (auto w : kScratch)
        for (std::size_t at = h.find(w); at != std::string_view::npos; at = h.find(w, at + 1)) {
            const std::size_t from = at > 60 ? at - 60 : 0;
            if (any_word_in(h, from, at - from + w.size() + 80, kOutputVerbs))
                return snippet(h, at, 60);
        }

    // 4. "all tests pass" stated as a fact.
    static constexpr std::array<std::string_view, 8> kPass{
        "tests pass", "tests passed", "tests now pass", "tests are passing",
        "tests all pass", "test suite passes", "test suite passed", "tests succeed"};
    for (auto w : kPass)
        for (std::size_t at = h.find(w); at != std::string_view::npos; at = h.find(w, at + 1)) {
            if (!word_at(h, at, w)) continue;
            if (hinted_before(h, at, 24, kHypothetical)) continue;
            if (hinted_before(h, at, 24, std::array<std::string_view, 6>{
                    "not", "no", "never", "expect", "ensure", "make sure"}))
                continue;
            return snippet(h, at > 12 ? at - 12 : 0, 40);
        }

    // 5. An "Output:" label over a code block (raw text: the fence matters).
    const std::string raw = fold(reply);
    for (std::size_t i = 0; i < raw.size();) {
        std::size_t e = raw.find('\n', i);
        if (e == std::string::npos) e = raw.size();
        std::string_view line = std::string_view(raw).substr(i, e - i);
        std::size_t k = line.find_first_not_of(" \t*#>-_");
        if (k != std::string_view::npos) {
            line = line.substr(k);
            for (std::string_view lab : {"output:", "stdout:", "it prints:", "this prints:",
                                         "result of running", "output from"}) {
                if (!line.starts_with(lab)) continue;
                const std::size_t next = raw.find("```", e);
                const bool fence_follows = next != std::string::npos && next - e < 160;
                if (fence_follows || lab == "output from" || lab == "result of running")
                    return snippet(line, 0, 40);
            }
        }
        i = e + 1;
    }
    return {};
}

}  // namespace xibe::run_claims
