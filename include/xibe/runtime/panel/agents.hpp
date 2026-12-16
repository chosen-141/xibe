#pragma once
// The Agents panel's view of the registry snapshot (Domain::agents): the
// row order and the counts. Shared by the reducer (cursor moves) and the
// view (rows, the composer chip), so the two can never disagree about which
// agent is "the next one down".

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "xibe/tool/agent_jobs.hpp"

namespace xibe::ui::panel::agents {

using Info  = tools::agent_jobs::Info;
using State = tools::agent_jobs::State;

// Running first, oldest first: a new run joins the bottom, so the rows you
// are looking at never jump. Then finished runs, newest first.
[[nodiscard]] inline std::vector<const Info*> ordered(const std::vector<Info>& all) {
    std::vector<const Info*> out;
    out.reserve(all.size());
    for (const auto& a : all) out.push_back(&a);
    std::stable_sort(out.begin(), out.end(), [](const Info* a, const Info* b) {
        const bool ra = a->state == State::Running, rb = b->state == State::Running;
        if (ra != rb) return ra;
        if (ra) return a->started < b->started;
        return a->ended > b->ended;
    });
    return out;
}

[[nodiscard]] inline const Info* find(const std::vector<Info>& all, std::string_view id) {
    for (const auto& a : all)
        if (a.id == id) return &a;
    return nullptr;
}

[[nodiscard]] inline std::size_t running(const std::vector<Info>& all, bool background_only) {
    std::size_t n = 0;
    for (const auto& a : all)
        if (a.state == State::Running && (!background_only || a.background)) ++n;
    return n;
}

// Where the cursor goes when nothing (or a vanished run) is selected: the
// first running background agent, else the first row.
[[nodiscard]] inline std::string default_selection(const std::vector<Info>& all) {
    const auto rows = ordered(all);
    for (const auto* a : rows)
        if (a->state == State::Running && a->background) return a->id;
    return rows.empty() ? std::string{} : rows.front()->id;
}

}  // namespace xibe::ui::panel::agents
