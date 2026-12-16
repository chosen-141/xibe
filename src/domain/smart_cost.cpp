#include "xibe/domain/smart_cost.hpp"

#include <algorithm>
#include <cstdio>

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

std::string needs_main_model(const TurnProgress& p, const TurnShape& expected) {
    // A strong model fails a call now and then (a stale old_text, a typo'd
    // path); three in a row, or half of a long run, is a model that can't
    // find its way through the task.
    if (p.fail_streak >= 3)
        return std::to_string(p.fail_streak) + " tool calls failed in a row";
    if (p.failed >= 4 && p.failed * 2 >= p.calls)
        return std::to_string(p.failed) + " of " + std::to_string(p.calls)
             + " tool calls failed";
    // Re-running a call it already made, with the same arguments, is a
    // model going in circles.
    if (p.repeats >= 3)
        return "repeated the same tool call " + std::to_string(p.repeats) + " times";
    // Far past what a turn like this takes: it was harder than it looked.
    const int budget = std::max(12, 4 * std::max(1, expected.requests));
    if (p.requests >= budget)
        return std::to_string(p.requests) + " rounds where about "
             + std::to_string(std::max(1, expected.requests)) + " is usual";
    return {};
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
