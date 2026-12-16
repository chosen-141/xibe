#pragma once
// The conversation on screen: the main thread, or a subagent's when the user
// has gone inside one (#156, m.ui.agent_view). The transcript views read it
// through these, so a subagent is drawn by exactly the code that draws the
// main conversation: xibe inside xibe.

#include "xibe/runtime/model.hpp"

namespace xibe::ui {

[[nodiscard]] inline bool viewing_agent(const Model& m) noexcept {
    return m.ui.agent_view.has_value();
}

// The Thread on screen.
[[nodiscard]] inline const Thread& shown(const Model& m) noexcept {
    return m.ui.agent_view ? m.ui.agent_view->thread : m.d.current;
}

// Is the conversation on screen working right now (its tail may be live)?
// The main turn's state says nothing about a subagent's.
[[nodiscard]] inline bool shown_active(const Model& m) noexcept {
    return m.ui.agent_view ? m.ui.agent_view->live : m.s.active();
}
[[nodiscard]] inline bool shown_streaming(const Model& m) noexcept {
    return m.ui.agent_view ? m.ui.agent_view->live : m.s.is_streaming();
}

}  // namespace xibe::ui
