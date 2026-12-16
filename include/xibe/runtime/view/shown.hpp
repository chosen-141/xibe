#pragma once
// Which conversation the view code is drawing (#156).
//
// The main conversation is always the one in the transcript and its
// scrollback. A subagent the user went inside is drawn in a window over it
// (maya::AgentWindow), and only while that window's rows are being built
// (AgentPass) does the view code read the agent's thread instead. So the
// main transcript keeps growing, freezing and committing to scrollback in
// order underneath, whatever is on top.

#include "xibe/runtime/model.hpp"

namespace xibe::ui {

// Set for the duration of building the agent window's rows. Loop thread only.
[[nodiscard]] bool agent_pass() noexcept;
class AgentPass {
public:
    AgentPass() noexcept;
    ~AgentPass();
    AgentPass(const AgentPass&) = delete;
    AgentPass& operator=(const AgentPass&) = delete;
private:
    bool prev_;
};

// Is the view drawing the agent the user is inside, right now?
[[nodiscard]] inline bool viewing_agent(const Model& m) noexcept {
    return m.ui.agent_view.has_value() && agent_pass();
}

// The Thread being drawn.
[[nodiscard]] inline const Thread& shown(const Model& m) noexcept {
    return viewing_agent(m) ? m.ui.agent_view->thread : m.d.current;
}

// Is the conversation being drawn working right now (its tail may be live)?
// The main turn's state says nothing about a subagent's.
[[nodiscard]] inline bool shown_active(const Model& m) noexcept {
    return viewing_agent(m) ? m.ui.agent_view->live : m.s.active();
}
[[nodiscard]] inline bool shown_streaming(const Model& m) noexcept {
    return viewing_agent(m) ? m.ui.agent_view->live : m.s.is_streaming();
}

}  // namespace xibe::ui
