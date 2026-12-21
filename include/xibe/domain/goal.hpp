#pragma once
// goal — `/goal <objective>`: keep working across turns until a reviewer,
// reading only the evidence in the conversation, says the objective is met.
//
// The loop: the user sets a goal, xibe sends a kickoff turn. Each time a turn
// ends with the agent idle, a cheap model reviews the round (everything since
// the last kickoff or continuation) and answers with one line of JSON:
// done, continue (with the next step), blocked (needs the user) or paused
// (the user asked to stop). "continue" sends a continuation turn; the rest
// settle the goal. A round budget and a stall counter keep it from spinning:
// the same "what is missing" twice in a row, or a round with no tool call,
// counts as a stall, and three stalls pause the goal.
//
// The objective is the user's words, so every prompt wraps it in
// <untrusted_objective> and says it is data, not higher-priority
// instructions; the reviewer is told the assistant claiming success is not
// evidence. Same shape as OpenCode's goal plugin, which this follows.
//
// Everything here is pure: the reducer (update/goal.cpp) owns the I/O.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace xibe { struct Message; }

namespace xibe::goal {

inline constexpr int         kMaxRounds    = 50;
inline constexpr int         kMaxStalls    = 3;
inline constexpr std::size_t kMaxObjective = 4000;
// Prefix of every message the goal loop sends. The transcript is the only
// record of where a round starts, so the marker is how the reviewer finds it,
// and how history recall knows the user didn't type it.
inline constexpr std::string_view kMarker = "[xibe goal] ";

enum class Status : std::uint8_t { Active, Paused, Done };

struct Goal {
    std::string objective;
    Status      status = Status::Active;
    int         rounds = 0;   // continuations sent
    int         stalls = 0;   // consecutive rounds without progress
    std::string reason;       // the reviewer's last word, or why it paused

    [[nodiscard]] bool active() const noexcept { return status == Status::Active; }
    bool operator==(const Goal&) const = default;
};

// What `/goal <args>` asks for.
struct Command {
    enum class Kind : std::uint8_t { Show, Set, Pause, Resume, Clear } kind = Kind::Show;
    std::string objective;   // Set only
};
[[nodiscard]] Command parse_command(std::string_view args);

enum class Verdict : std::uint8_t { Done, Continue, Blocked, Paused };
struct Judgement {
    Verdict     verdict = Verdict::Continue;
    std::string reason;
    std::string next_step;
};
// The reviewer's reply: one JSON object, possibly wrapped in a code fence or
// a sentence. nullopt when there is no usable verdict.
[[nodiscard]] std::optional<Judgement> parse_verdict(std::string_view reply);

// The slice of the conversation the reviewer reads.
struct Round {
    bool        found    = false;  // a goal message starts the round
    bool        progress = false;  // the agent ran at least one tool
    bool        user_spoke = false;  // the user typed something this round
    std::string excerpt;           // the round as plain text, capped
};
[[nodiscard]] Round current_round(std::span<const Message> messages,
                                  std::size_t max_bytes = 24 * 1024);

[[nodiscard]] std::string kickoff_text(std::string_view objective);
[[nodiscard]] std::string continuation_text(std::string_view objective,
                                            std::string_view feedback);
[[nodiscard]] std::string judge_system_prompt();
[[nodiscard]] std::string judge_prompt(std::string_view objective, const Round& round,
                                       std::span<const std::string> running_jobs = {});

// What the reducer does with a verdict. Updates `g` (rounds, stalls, status,
// reason) and says what to send or show.
struct Outcome {
    enum class Kind : std::uint8_t { Continue, Done, Paused } kind = Kind::Paused;
    std::string text;   // Continue: the continuation turn; else the reason
};
[[nodiscard]] Outcome settle(Goal& g, const std::optional<Judgement>& j, bool progress);

// One line for the status bar / `/goal` with no arguments.
[[nodiscard]] std::string describe(const Goal& g);

[[nodiscard]] nlohmann::json to_json(const Goal& g);
// A goal read back from disk comes back paused: nothing drives it until the
// user resumes, and a restarted xibe must not start spending on its own.
[[nodiscard]] std::optional<Goal> from_json(const nlohmann::json& j);

}  // namespace xibe::goal
