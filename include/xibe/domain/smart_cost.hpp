#pragma once
// xibe::smart cost model — what a turn costs on a model, counting the prompt
// cache, so Smart Mode routes to save money rather than only to a cheaper
// price list.
//
// Why this exists: on a long conversation the prompt cache is most of the
// bill (docs/design/prompt-cache.md: cache writes were 64% of a real
// thread's usage). A model's cache is its own. Sending a "trivial" turn to a
// cheaper model means that model writes the WHOLE conversation into its
// cache first, and the stronger model then has to re-read (or re-write) what
// the cheap turn added when the conversation comes back to it. With a warm
// 150k prefix on Opus 5.5 ($0.20/M to read), a one-word "yes" routed to
// Sonnet 5.5 pays $2.50/M to write those 150k: about 12x more for the same
// turn. The classifier only sees how hard a prompt LOOKS; this sees what it
// COSTS.
//
// Everything here is pure (no clock, no globals) so the decision table is
// unit-testable. Prices are models.dev's (catalog_price_for): USD per
// million tokens, refreshed daily, never bundled.

#include <string>
#include <string_view>

#include "xibe/domain/catalog.hpp"     // ModelPrice, TokenPrice
#include "xibe/domain/complexity.hpp"  // Complexity

namespace xibe::smart {

// The shape of a turn this session tends to have at a given tier: how many
// requests it makes (one per tool round, plus the final reply), how much
// each adds to the prompt besides the reply (tool results), and how long
// each reply is. Learned per session (StreamState::smart_shape); these are
// the defaults before there is any history.
struct TurnShape {
    int requests = 4;
    int growth   = 3000;   // tokens each request adds besides its reply
    int output   = 600;    // tokens each request writes
    int secs     = 60;     // how long the turn runs, start to end
};

// Before a session has history at a tier. A "yes" is a reply or two; a
// design question reads around, delegates, and writes more.
[[nodiscard]] constexpr TurnShape default_shape(Complexity tier) noexcept {
    switch (tier) {
        case Complexity::Trivial:  return {2, 1500, 300, 30};
        case Complexity::Simple:   return {3, 2500, 500, 60};
        case Complexity::Standard: return {5, 3000, 700, 120};
        case Complexity::Complex:  return {8, 4000, 900, 240};
    }
    return {};
}

// Cache prices the database left out. A missing read price means the model
// gets no discount for a cached prompt; a missing write price means writing
// the cache costs what plain input does (OpenAI's automatic caching).
[[nodiscard]] inline double read_price(const TokenPrice& p) noexcept {
    return p.cache_read >= 0.0 ? p.cache_read : p.input;
}
[[nodiscard]] inline double write_price(const TokenPrice& p) noexcept {
    return p.cache_write >= 0.0 ? p.cache_write : p.input;
}

// USD for a turn of `shape`, starting from a prompt of `prompt` tokens of
// which the first `warm` are already in this model's cache. Each request
// reads what the previous one cached, writes what is new since, and its
// reply and tool results join the prompt for the next one.
[[nodiscard]] double turn_cost(const ModelPrice& price, const TurnShape& shape,
                               int prompt, int warm) noexcept;

// USD for a turn whose usage is KNOWN, as the provider reported it.
[[nodiscard]] double billed_cost(const ModelPrice& price, int prompt,
                                 long long input, long long cache_read,
                                 long long cache_write, long long output) noexcept;

// One model a turn could run on.
struct RouteOption {
    std::string model;
    ModelPrice  price;
    int         warm = 0;          // tokens of this conversation in its cache
};

// What leaving a warm model costs when the conversation comes back to it.
struct ReturnTrip {
    double odds     = 0.6;   // chance the next turn runs on the warm model again
    bool   expires  = false; // its cache will have lapsed by then
};

// The two sides of a routing decision, in USD.
struct RouteCost {
    double stay   = 0.0;   // the turn on the warm, stronger model
    double go     = 0.0;   // on the cheaper model, return trip included
    double back   = 0.0;   // the return-trip part of `go`
    [[nodiscard]] bool stay_wins() const noexcept { return stay <= go; }
    [[nodiscard]] double saving() const noexcept {
        return stay_wins() ? go - stay : stay - go;
    }
};

// Price both sides. `stay` is a model whose cache holds this conversation;
// `go` is the cheaper model the classifier picked. Going there writes
// `go.warm`..prompt into the cheap model's cache, and on the way back the
// warm model must cache everything the cheap turn added (and the whole
// prompt again when its cache lapses meanwhile).
[[nodiscard]] RouteCost price_route(const RouteOption& stay, const RouteOption& go,
                                    const TurnShape& shape, int prompt,
                                    const ReturnTrip& back) noexcept;

// How a turn on a cheaper model is going, read from its own tool rounds.
struct TurnProgress {
    int requests    = 0;   // requests the turn has made so far
    int calls       = 0;   // tool calls it has made (ones you declined aside)
    int failed      = 0;   // of which failed
    int fail_streak = 0;   // failures in a row, newest last
    int repeats     = 0;   // calls identical to an earlier one this turn
    // Builds and test runs that failed in a row after the turn's first edit
    // (a passing one resets it): the model's fixes are not working.
    int check_fail_streak = 0;
};

// Why the rest of a turn should move up to your main model, or "" to leave
// it where it is. Cheap only counts if the work gets done: a small model
// that keeps failing re-reads the whole prompt every round and still ends
// without an answer, which costs more than the main model would have.
//
// Only signals with an outcome behind them: failed tool calls, a repeated
// call, a build or test that keeps failing after its edits. Not the number
// of rounds: escalating on turn count did no better than escalating the
// same share of tasks at random in an offline SWE-bench replay
// (getnadir.com/blog/when-llm-routing-does-not-help).
[[nodiscard]] std::string needs_main_model(const TurnProgress& p);

// Whether a shell command builds or tests the project (cmake --build, ctest,
// cargo test, pytest, npm test, go test, ...): its exit status is a real
// check on the edits before it.
[[nodiscard]] bool is_check_command(std::string_view command);

// "$0.42", "$0.031", "<$0.001": enough digits to compare two routes.
[[nodiscard]] std::string format_usd(double usd);

} // namespace xibe::smart
