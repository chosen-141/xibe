#pragma once
// agentty::prefill::gather - reads the world compose() needs, once per turn.
//
// The imperative half of the prompt builder: the working directory, the
// sandbox posture, the user's AGENTS.md and CLAUDE.md files, learned memory
// and the skills catalog. compose() (compose.hpp) turns the result into text
// without touching anything else, so the token gauge and the turn build from
// the same values.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "agentty/domain/prefill_config.hpp"
#include "agentty/prefill/compose.hpp"
#include "agentty/util/io.hpp"

namespace agentty::prefill {

// Reads only what an `on` section shows; every other field stays empty.
[[nodiscard]] Inputs gather(Io, SectionSet on);

// gather(), read once per `pin_key` and reused after that. The system prompt
// is the first thing a provider caches after the tools, so any change to it
// (a `remember`, recall bumping a fact's hit count and reordering the block,
// an AGENTS.md edit) rewrites the whole conversation at the cache-write rate:
// on a 600k thread one such request costs more than a hundred cached ones.
// The launch path keys this on thread id + compaction count, so a thread sees
// the files as they were when it started or last compacted (the history is
// rewritten then anyway). A changed section set gathers again. An empty key
// gathers every time. Holds the newest kMaxPinned keys.
inline constexpr std::size_t kMaxPinned = 32;
[[nodiscard]] Inputs gather_pinned(Io, SectionSet on, std::string_view pin_key);

// The learned-memory records a prompt with `shown` sections shows, for both
// scopes, by id: none when LearnedMemory is off. The one selection rule,
// shared with retrieval's "is this fact already in the prompt?"
[[nodiscard]] std::vector<std::string> learned_ids_in_prompt(SectionSet shown);

// The system prompt for the agentty preset (lean = false) or kLeanSections
// with the agentty identity (lean = true, for subagents, which never call the
// memory tools and do not drive skills). Gathers, then composes. `reach` is
// what the request's plan lets the model reach (Composition::reach);
// kReachEverything renders every block as written.
[[nodiscard]] std::string default_system_prompt(Io, bool lean, const Reach& reach);

// default_system_prompt() with the provider's overlay (prompt_overlay)
// appended; the policy layer uses it so overlays take effect.
[[nodiscard]] std::string system_prompt_with_overlay(Io, std::string_view provider_id,
                                                     bool lean, const Reach& reach);

} // namespace agentty::prefill
