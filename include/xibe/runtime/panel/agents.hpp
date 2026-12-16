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

[[nodiscard]] inline const Info* find(const std::vector<Info>& all, std::string_view id);

// Running first, oldest first: a new run joins the bottom, so the rows you
// are looking at never jump. Then finished runs, newest first. An agent's
// own subagents follow it, indented (a tree, like the calls nest).
[[nodiscard]] inline std::vector<const Info*> ordered(const std::vector<Info>& all) {
    auto by_rank = [](const Info* a, const Info* b) {
        const bool ra = a->state == State::Running, rb = b->state == State::Running;
        if (ra != rb) return ra;
        if (ra) return a->started < b->started;
        return a->ended > b->ended;
    };
    std::vector<const Info*> roots;
    for (const auto& a : all)
        if (a.parent.empty() || !find(all, a.parent)) roots.push_back(&a);
    std::stable_sort(roots.begin(), roots.end(), by_rank);
    std::vector<const Info*> out;
    out.reserve(all.size());
    auto add = [&](auto&& self, const Info* a, int guard) -> void {
        out.push_back(a);
        if (guard > 16) return;
        std::vector<const Info*> kids;
        for (const auto& k : all)
            if (k.parent == a->id) kids.push_back(&k);
        std::stable_sort(kids.begin(), kids.end(), by_rank);
        for (const auto* k : kids) self(self, k, guard + 1);
    };
    for (const auto* r : roots) add(add, r, 0);
    return out;
}

[[nodiscard]] inline const Info* find(const std::vector<Info>& all, std::string_view id) {
    for (const auto& a : all)
        if (a.id == id) return &a;
    return nullptr;
}

// The agents above `id`, outermost first (empty for one the main
// conversation started). Bounded: a cycle can't hang the UI.
[[nodiscard]] inline std::vector<std::string> ancestors(const std::vector<Info>& all,
                                                        std::string_view id) {
    std::vector<std::string> up;
    const Info* a = find(all, id);
    for (int guard = 0; a && !a->parent.empty() && guard < 16; ++guard) {
        up.insert(up.begin(), a->parent);
        a = find(all, a->parent);
    }
    return up;
}

// How deep `a` sits under the main conversation (0: started by it).
[[nodiscard]] inline int depth(const std::vector<Info>& all, const Info& a) {
    return static_cast<int>(ancestors(all, a.id).size());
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
