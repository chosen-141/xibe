// agents.cpp — the Agents panel reducer (#156).
//
// The panel is a window onto the subagent registry (tools::agent_jobs): the
// snapshot arrives as AgentsChanged and is kept on the Model; everything the
// user does to a run (message it, move it to the background, stop it) is a
// Cmd, because the registry lives off the UI thread. Nothing here waits.

#include "xibe/runtime/app/update/internal.hpp"
#include "xibe/runtime/app/update.hpp"

#include <utility>

#include <maya/core/overload.hpp>

#include "xibe/runtime/app/cmd_factory.hpp"
#include "xibe/runtime/panel/agents.hpp"
#include "xibe/runtime/view/helpers.hpp"

namespace pn = xibe::ui::panel;
namespace pa = xibe::ui::panel::agents;

namespace xibe::app::detail {

using namespace xibe::msg;

Cmd agent_view_send(Model& m) {
    auto& v = m.ui.agent_view;
    if (!v) return Cmd::none();
    std::string text = m.ui.composer.text;
    while (!text.empty() && (text.back() == ' ' || text.back() == '\n')) text.pop_back();
    std::size_t lead = 0;
    while (lead < text.size() && (text[lead] == ' ' || text[lead] == '\n')) ++lead;
    text.erase(0, lead);
    if (text.empty()) return Cmd::none();
    const auto* a = pa::find(m.d.agents, v->id);
    if (!a) return set_status_toast(m, "That agent is no longer in the list \xc2\xb7 Esc to go back");
    const bool running = a->state == pa::State::Running;
    if (!running && !a->resumable)
        return set_status_toast(m, a->agent_type
            + " has finished \xc2\xb7 Esc, then ask xibe to follow up and it picks up where it left off");
    reset_composer_draft(m.ui.composer);
    // Shown at once as queued under its transcript; the stream replaces it
    // with the real turn when the agent reads it.
    v->queued.push_back(text);
    // A finished one carries on in the background, its report going to the
    // conversation that started it.
    if (!running) return cmd::agent_resume(v->id, std::move(text));
    return cmd::agent_steer(v->id, std::move(text));
}

Cmd agents_update(Model& m, msg::AgentsMsg am) {
    return std::visit(maya::overload{
        [&](OpenAgents) -> Cmd {
            pn::Agents pane{};
            pane.selected = pa::default_selection(m.d.agents);
            m.ui.panel.descend(std::move(pane));
            return Cmd::none();
        },
        [&](CloseAgents) -> Cmd {
            ascend(m);
            return Cmd::none();
        },
        [&](AgentsMove e) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p) return Cmd::none();
            const auto rows = pa::ordered(m.d.agents);
            if (rows.empty()) return Cmd::none();
            int at = 0;
            for (std::size_t i = 0; i < rows.size(); ++i)
                if (rows[i]->id == p->selected) at = static_cast<int>(i);
            const int n = static_cast<int>(rows.size());
            at = std::clamp(at + e.delta, 0, n - 1);
            p->selected     = rows[static_cast<std::size_t>(at)]->id;
            p->confirm_stop = false;
            return Cmd::none();
        },
        [&](AgentsSend) -> Cmd {
            // Enter: go inside the selected agent.
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p || !pa::find(m.d.agents, p->selected)) return Cmd::none();
            return agents_update(m, msg::AgentsMsg{OpenAgentView{p->selected}});
        },
        [&](AgentsStop) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p) return Cmd::none();
            const auto* a = pa::find(m.d.agents, p->selected);
            if (!a || a->state != pa::State::Running) return Cmd::none();
            // Two presses: a stop throws away the rest of the run's work.
            if (!p->confirm_stop) {
                p->confirm_stop = true;
                return Cmd::none();
            }
            p->confirm_stop = false;
            return cmd::agent_stop(a->id);
        },
        [&](AgentsBackground) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p) return Cmd::none();
            p->confirm_stop = false;
            const auto* a = pa::find(m.d.agents, p->selected);
            if (!a || a->state != pa::State::Running) return Cmd::none();
            if (a->background) return set_status_toast(m, a->agent_type + " is already in the background");
            return Cmd::batch(cmd::agent_to_background(a->id),
                              set_status_toast(m, a->agent_type
                                  + " moved to the background; its report will arrive in the thread"));
        },
        [&](AgentsChanged& e) -> Cmd {
            m.d.agents = std::move(e.agents);
            ++m.d.agents_rev;
            if (auto* p = m.ui.panel.get<pn::Agents>())
                if (!pa::find(m.d.agents, p->selected))
                    p->selected = pa::default_selection(m.d.agents);
            if (auto& v = m.ui.agent_view)
                if (const auto* a = pa::find(m.d.agents, v->id))
                    v->live = a->state == pa::State::Running;
            return Cmd::none();
        },
        [&](OpenAgentView& e) -> Cmd {
            if (!pa::find(m.d.agents, e.id)) return Cmd::none();
            m.ui.panel.close<pn::Agents>();
            if (m.ui.agent_view && m.ui.agent_view->id == e.id) return Cmd::none();
            // The main composer's draft waits for the way back out.
            std::string main_draft = m.ui.agent_view ? std::move(m.ui.agent_view->main_draft)
                                                     : std::move(m.ui.composer.text);
            reset_composer_draft(m.ui.composer);
            Model::UI::AgentView v;
            v.id         = e.id;
            v.path       = pa::ancestors(m.d.agents, e.id);
            v.thread.id  = ThreadId{e.id};
            v.live       = pa::find(m.d.agents, e.id)->state == pa::State::Running;
            v.main_draft = std::move(main_draft);
            m.ui.agent_view = std::move(v);
            return cmd::swap_content_inline(m.d.ui().scrollback);
        },
        [&](CloseAgentView) -> Cmd {
            if (!m.ui.agent_view) return Cmd::none();
            // One level up: to the agent that started this one, or home.
            if (!m.ui.agent_view->path.empty()) {
                const std::string parent = m.ui.agent_view->path.back();
                if (pa::find(m.d.agents, parent)) {
                    auto& v = *m.ui.agent_view;
                    reset_composer_draft(m.ui.composer);
                    v.id = parent;
                    v.path.pop_back();
                    v.thread = Thread{};
                    v.thread.id = ThreadId{parent};
                    v.rev = 0;
                    v.queued.clear();
                    v.live = pa::find(m.d.agents, parent)->state == pa::State::Running;
                    return cmd::swap_content_inline(m.d.ui().scrollback);
                }
            }
            std::string draft = std::move(m.ui.agent_view->main_draft);
            m.ui.agent_view.reset();
            reset_composer_draft(m.ui.composer);
            m.ui.composer.text   = std::move(draft);
            m.ui.composer.cursor = static_cast<int>(m.ui.composer.text.size());
            // Back to the main thread exactly as a thread switch shows one:
            // its sealed history rebuilt, then the screen swapped.
            rehydrate_frozen(m);
            m.ui.needs_warmup_render    = !m.ui.frozen.empty();
            m.ui.pending_rehydrate_trim = !m.ui.frozen.empty();
            return cmd::swap_content_inline(m.d.ui().scrollback);
        },
        [&](AgentTranscript& e) -> Cmd {
            auto& v = m.ui.agent_view;
            if (!v || v->id != e.id) return Cmd::none();
            v->thread.messages = std::move(e.t.messages);
            v->rev    = e.t.rev;
            v->live   = e.t.live;
            v->queued = std::move(e.t.queued);
            return Cmd::none();
        },
        [&](AgentResumeFailed& e) -> Cmd {
            // Its preview goes; the words go back in the box to try again.
            if (auto& v = m.ui.agent_view; v && v->id == e.id && !v->queued.empty()) {
                if (m.ui.composer.text.empty()) {
                    m.ui.composer.text   = std::move(v->queued.back());
                    m.ui.composer.cursor = static_cast<int>(m.ui.composer.text.size());
                }
                v->queued.pop_back();
            }
            return set_status_toast(m, "Couldn't carry it on: " + e.why);
        },
    }, am);
}

}  // namespace xibe::app::detail
