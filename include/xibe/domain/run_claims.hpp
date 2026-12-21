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

// ── #159: "complete and playable", and it never ran ──────────────────────
//
// The model built a browser game, tried `node --check`, got "node: not
// found", wrote "No JS runtime available, so I'll do a careful static
// review", and ended on "The game is complete and playable." Two files
// used different clocks, so the bots could never fire. The agent loop asks
// these of a final answer: did a command fail because its program wasn't
// there (and nothing later ran that program), and does the answer call the
// work working without saying it was only read?

// The program a command output says it could not find, or empty:
//   sh: 1: node: not found          bash: node: command not found
//   zsh: command not found: node    'node' is not recognized as ...
//   /usr/bin/env: 'node': No such file or directory
[[nodiscard]] inline std::string missing_program(std::string_view output) {
    using namespace detail;
    auto plausible = [](std::string_view n) {
        if (n.empty() || n.size() > 40) return false;
        for (char c : n)
            if (c == ' ' || c == '\'' || c == '"' || c == ':') return false;
        return true;
    };
    auto unquote = [](std::string_view s) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\'' || s.front() == '`'
                              || s.front() == '"' || s.front() == '\xe2'))
            s.remove_prefix(s.front() == '\xe2' && s.size() >= 3 ? 3 : 1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\'' || s.back() == '"'
                              || s.back() == '\r'))
            s.remove_suffix(1);
        if (s.size() >= 3 && s.substr(s.size() - 3) == "\xe2\x80\x99") s.remove_suffix(3);
        if (const auto sl = s.rfind('/'); sl != std::string_view::npos) s.remove_prefix(sl + 1);
        return s;
    };
    static constexpr std::array<std::string_view, 9> kShells{
        "sh:", "bash:", "zsh:", "dash:", "ash:", "ksh:", "fish:", "/bin/sh:", "/bin/bash:"};
    std::size_t i = 0;
    while (i < output.size()) {
        std::size_t e = output.find('\n', i);
        if (e == std::string_view::npos) e = output.size();
        const std::string_view line = output.substr(i, e - i);
        // Lowercased in place: indices into it must stay indices into `line`
        // (fold() rewrites curly apostrophes, which shifts them).
        std::string low(line);
        for (char& c : low)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const std::string_view l = low;
        i = e + 1;
        // zsh puts the name last.
        if (const auto p = l.find("command not found: "); p != std::string_view::npos) {
            const auto n = unquote(line.substr(p + 19));
            if (plausible(n)) return std::string{n};
            continue;
        }
        std::size_t p = l.find(": command not found");
        bool shell_form = p != std::string_view::npos;
        if (!shell_form) {
            p = l.find(": not found");
            if (p != std::string_view::npos) {
                const auto k = l.find_first_not_of(' ');
                for (auto s : kShells)
                    if (k != std::string_view::npos && l.substr(k).starts_with(s)) shell_form = true;
            }
        }
        if (shell_form) {
            std::string_view head = line.substr(0, p);
            if (const auto c = head.rfind(": "); c != std::string_view::npos)
                head.remove_prefix(c + 2);
            const auto n = unquote(head);
            if (plausible(n)) return std::string{n};
            continue;
        }
        if (const auto q = l.find(" is not recognized as an internal or external command");
            q != std::string_view::npos) {
            const auto n = unquote(line.substr(0, q));
            if (plausible(n)) return std::string{n};
            continue;
        }
        if (l.find("env: ") != std::string_view::npos
            && l.find(": no such file or directory") != std::string_view::npos) {
            const auto a = l.find("env: ") + 5;
            const auto b = l.find(": no such file or directory", a);
            if (b != std::string_view::npos && b > a) {
                const auto n = unquote(line.substr(a, b - a));
                if (plausible(n)) return std::string{n};
            }
        }
    }
    return {};
}

// One command the run executed, and what it printed.
struct Ran {
    std::string_view command;
    std::string_view output;
};

// A program some command could not find, which no later command then ran
// cleanly; empty when every missing program turned up after all.
[[nodiscard]] inline std::string never_found(const Ran* runs, std::size_t n) {
    using namespace detail;
    std::string missing;
    for (std::size_t r = 0; r < n; ++r) {
        if (auto p = missing_program(runs[r].output); !p.empty()) { missing = std::move(p); continue; }
        if (missing.empty()) continue;
        const std::string out = fold(runs[r].output);
        if (out.find("exit code ") != std::string::npos) continue;   // it failed too
        const std::string cmd = fold(runs[r].command);
        const std::string want = fold(missing);
        for (std::size_t at = cmd.find(want); at != std::string::npos; at = cmd.find(want, at + 1)) {
            const bool left  = at == 0 || !(word_char(cmd[at - 1]) || cmd[at - 1] == '-');
            const std::size_t end = at + want.size();
            const bool right = end >= cmd.size() || !(word_char(cmd[end]) || cmd[end] == '-');
            if (left && right) { missing.clear(); break; }
        }
    }
    return missing;
}

// The phrase that calls the work working, or empty. An answer that also says
// it was not run ("couldn't run it", "static review", "untested") claims
// nothing; neither does "should work" or "to make sure it works".
[[nodiscard]] inline std::string works_claim(std::string_view reply) {
    using namespace detail;
    const std::string p = fold(prose_of(reply));
    const std::string_view h = p;

    static constexpr std::array<std::string_view, 33> kHedge{
        "not run", "not been run", "never run", "never ran", "couldn't run", "could not run",
        "can't run", "cannot run", "unable to run", "not able to run", "wasn't able to run",
        "without running", "haven't run", "have not run", "didn't run", "did not run",
        "not executed", "never executed", "not tested", "untested", "haven't tested",
        "have not tested", "didn't test", "did not test", "couldn't test", "could not test",
        "static review", "static check", "statically", "by reading", "manual trace",
        "only read", "not verified"};
    for (auto w : kHedge)
        for (std::size_t at = h.find(w); at != std::string_view::npos; at = h.find(w, at + 1))
            if (word_at(h, at, w)) return {};

    static constexpr std::array<std::string_view, 18> kWorks{
        "playable", "fully functional", "fully working", "works correctly",
        "works as expected", "works as intended", "works perfectly", "works end to end",
        "works end-to-end", "runs correctly", "runs without errors", "runs fine",
        "everything works", "it works", "is working", "are working", "now works",
        "ready to play"};
    static constexpr std::array<std::string_view, 21> kNot{
        "not", "no", "never", "isn't", "aren't", "wasn't", "if", "when", "once", "until",
        "would", "could", "should", "might", "may", "will", "ensure", "sure", "check",
        "verify", "whether"};
    for (auto w : kWorks)
        for (std::size_t at = h.find(w); at != std::string_view::npos; at = h.find(w, at + 1)) {
            if (!word_at(h, at, w)) continue;
            if (hinted_before(h, at, 28, kNot)) continue;
            std::size_t from = at > 24 ? at - 24 : 0;
            if (from > 0)
                if (const auto sp = h.find(' ', from); sp != std::string_view::npos && sp < at)
                    from = sp + 1;
            return snippet(h, from, at - from + w.size() + 1);
        }
    return {};
}

}  // namespace xibe::run_claims
