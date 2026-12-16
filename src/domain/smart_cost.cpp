#include "xibe/domain/smart_cost.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <vector>

namespace xibe::smart {

double turn_cost(const ModelPrice& price, const TurnShape& shape,
                 int prompt, int warm) noexcept {
    const int requests = std::max(1, shape.requests);
    const double growth = std::max(0, shape.growth);
    const double output = std::max(0, shape.output);
    double p = std::max(0, prompt);
    double cached = std::clamp<double>(warm, 0.0, p);
    double usd = 0.0;
    for (int i = 0; i < requests; ++i) {
        const TokenPrice& t = price.at(static_cast<int>(p));
        usd += cached * read_price(t) + (p - cached) * write_price(t)
             + output * t.output;
        cached = p;                 // what was sent is cached now
        p += output + growth;       // the reply and its tool results join
    }
    return usd / 1e6;
}

double billed_cost(const ModelPrice& price, int prompt, long long input,
                   long long cache_read, long long cache_write,
                   long long output) noexcept {
    const TokenPrice& t = price.at(prompt);
    return (static_cast<double>(std::max(0LL, input)) * t.input
          + static_cast<double>(std::max(0LL, cache_read)) * read_price(t)
          + static_cast<double>(std::max(0LL, cache_write)) * write_price(t)
          + static_cast<double>(std::max(0LL, output)) * t.output) / 1e6;
}

RouteCost price_route(const RouteOption& stay, const RouteOption& go,
                      const TurnShape& shape, int prompt,
                      const ReturnTrip& back) noexcept {
    RouteCost c;
    c.stay = turn_cost(stay.price, shape, prompt, stay.warm);
    const double there = turn_cost(go.price, shape, prompt, go.warm);
    // Coming back, the warm model reads the cheap turn's additions at its
    // write price instead of the read price it would have paid had it
    // written them itself; a lapsed cache re-writes the whole prompt too.
    const int requests = std::max(1, shape.requests);
    const double added = static_cast<double>(requests)
                       * (std::max(0, shape.output) + std::max(0, shape.growth));
    const int after = prompt + static_cast<int>(added);
    const TokenPrice& t = stay.price.at(after);
    const double premium = std::max(0.0, write_price(t) - read_price(t));
    const double rewrite = added + (back.expires ? std::max(0, prompt) : 0);
    c.back = std::clamp(back.odds, 0.0, 1.0) * rewrite * premium / 1e6;
    c.go = there + c.back;
    return c;
}

std::string needs_main_model(const TurnProgress& p) {
    // A strong model fails a call now and then (a stale old_text, a typo'd
    // path); three in a row, or half of a long run, is a model that can't
    // find its way through the task.
    if (p.fail_streak >= 3)
        return std::to_string(p.fail_streak) + " tool calls failed in a row";
    if (p.failed >= 4 && p.failed * 2 >= p.calls)
        return std::to_string(p.failed) + " of " + std::to_string(p.calls)
             + " tool calls failed";
    // The project's own build or tests rejected its fixes twice running.
    if (p.check_fail_streak >= 2)
        return "build/tests failed " + std::to_string(p.check_fail_streak)
             + " times after its edits";
    // Re-running a call it already made, with the same arguments, is a
    // model going in circles.
    if (p.repeats >= 3)
        return "repeated the same tool call " + std::to_string(p.repeats) + " times";
    return {};
}

bool is_check_command(std::string_view command) {
    // Each segment of the pipeline/list, lowercased with single spaces, then
    // matched on how it STARTS after wrappers (timeout 60, env X=1, time,
    // nice, sudo): "grep -rn make src" is a search, not a build.
    static constexpr std::string_view kChecks[] = {
        "cmake --build", "ctest", "make", "gmake", "ninja", "meson test", "meson compile",
        "cargo build", "cargo test", "cargo check", "cargo clippy", "cargo nextest",
        "go build", "go test", "go vet",
        "npm test", "npm run test", "npm run build", "npm run check", "npm run lint",
        "pnpm test", "pnpm run test", "pnpm build", "pnpm run build",
        "yarn test", "yarn build", "bun test", "deno test", "npx tsc", "tsc",
        "npx jest", "jest", "npx vitest", "vitest", "pytest", "python -m pytest",
        "python3 -m pytest", "tox", "mvn", "gradle", "./gradlew", "dotnet build",
        "dotnet test", "bazel build", "bazel test", "swift build", "swift test",
        "zig build", "mix test", "rspec", "bundle exec rspec", "phpunit", "rake test",
    };
    static constexpr std::string_view kWrappers[] = {"timeout", "env", "time", "nice", "sudo",
                                                     "command", "exec", "nohup", "stdbuf"};
    auto is_sep = [](char ch) { return ch == ';' || ch == '&' || ch == '|' || ch == '\n'
                                    || ch == '(' || ch == ')'; };
    std::size_t i = 0;
    while (i < command.size()) {
        std::size_t j = i;
        while (j < command.size() && !is_sep(command[j])) ++j;
        // Normalise the segment into words.
        std::vector<std::string> w;
        std::string cur;
        for (std::size_t k = i; k <= j; ++k) {
            const char ch = k < j ? command[k] : ' ';
            if (ch == ' ' || ch == '\t') {
                if (!cur.empty()) w.push_back(std::move(cur)), cur.clear();
            } else {
                cur.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
            }
        }
        // Skip wrappers and their arguments (numbers, VAR=value, -flags).
        std::size_t s = 0;
        while (s < w.size()) {
            const std::string& t = w[s];
            const bool wrapper = std::ranges::find(kWrappers, std::string_view{t})
                                 != std::end(kWrappers);
            const bool assign = t.find('=') != std::string::npos;
            const bool arg = s > 0 && (t.front() == '-'
                || std::isdigit(static_cast<unsigned char>(t.front())));
            if (!wrapper && !assign && !arg) break;
            ++s;
        }
        std::string seg;
        for (std::size_t k = s; k < w.size(); ++k) {
            if (!seg.empty()) seg.push_back(' ');
            seg += w[k];
        }
        seg.push_back(' ');
        for (auto c : kChecks) {
            std::string want{c};
            want.push_back(' ');
            if (seg.starts_with(want)) return true;
        }
        i = j + 1;
    }
    return false;
}

std::string format_usd(double usd) {
    char buf[32];
    if (usd < 0.001) return "<$0.001";
    if (usd < 0.1) std::snprintf(buf, sizeof buf, "$%.3f", usd);
    else if (usd < 100.0) std::snprintf(buf, sizeof buf, "$%.2f", usd);
    else std::snprintf(buf, sizeof buf, "$%.0f", usd);
    return buf;
}

} // namespace xibe::smart
