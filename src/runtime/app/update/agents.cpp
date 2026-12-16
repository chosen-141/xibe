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

namespace {

// The message box holds one line; a pasted or typed newline becomes a space
// (the agent reads prose, and a line break here would only hide the caret).
std::string flat(std::string s) {
    for (auto& c : s)
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    return s;
}

// A message is short by nature; this only stops a runaway paste.
constexpr std::size_t kInputMax = 4000;

void insert(pn::Agents& p, const std::string& add) {
    if (p.input.size() + add.size() > kInputMax) return;
    p.input.insert(static_cast<std::size_t>(p.input_cursor), add);
    p.input_cursor += static_cast<int>(add.size());
    p.confirm_stop = false;
}

}  // namespace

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
        [&](AgentsInput e) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p) return Cmd::none();
            insert(*p, flat(ui::utf8_encode(e.ch)));
            return Cmd::none();
        },
        [&](AgentsPaste& e) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p) return Cmd::none();
            insert(*p, flat(std::move(e.text)));
            return Cmd::none();
        },
        [&](AgentsBackspace) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p || p->input_cursor <= 0) return Cmd::none();
            const int at = ui::utf8_prev(p->input, p->input_cursor);
            p->input.erase(static_cast<std::size_t>(at),
                           static_cast<std::size_t>(p->input_cursor - at));
            p->input_cursor = at;
            p->confirm_stop = false;
            return Cmd::none();
        },
        [&](AgentsSend) -> Cmd {
            auto* p = m.ui.panel.get<pn::Agents>();
            if (!p) return Cmd::none();
            p->confirm_stop = false;
            std::string text = p->input;
            while (!text.empty() && text.back() == ' ') text.pop_back();
            while (!text.empty() && text.front() == ' ') text.erase(text.begin());
            if (text.empty()) return Cmd::none();
            const auto* a = pa::find(m.d.agents, p->selected);
            if (!a) return set_status_toast(m, "Pick an agent to message first");
            if (a->state != pa::State::Running)
                return set_status_toast(m, a->agent_type + " already finished; "
                                           "ask the main agent to follow up on it");
            p->input.clear();
            p->input_cursor = 0;
            return cmd::agent_steer(a->id, std::move(text));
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
            return Cmd::none();
        },
    }, am);
}

}  // namespace xibe::app::detail
