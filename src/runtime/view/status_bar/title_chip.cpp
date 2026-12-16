#include "xibe/runtime/view/status_bar/title_chip.hpp"

#include "xibe/runtime/panel/agents.hpp"
#include "xibe/runtime/view/helpers.hpp"
#include "xibe/runtime/view/palette.hpp"

namespace xibe::ui {

maya::TitleChip::Config title_chip_config(const Model& m) {
    maya::TitleChip::Config cfg;
    cfg.title      = m.d.current.title;
    cfg.edge_color = phase_color(m.s.phase);
    cfg.text_color = fg;
    // a cap, not a width: the status bar still fits it to the columns left
    // over, so a wide terminal shows the whole title instead of 28 chars
    cfg.max_chars  = 60;
    // Inside a subagent (#156) the conversation on screen is its own: its
    // task names it. The path (xibe › explorer) sits by the composer.
    if (const auto& v = m.ui.agent_view)
        if (const auto* a = ui::panel::agents::find(m.d.agents, v->id)) {
            cfg.title      = a->title.empty() ? a->agent_type : a->title;
            cfg.edge_color = role_brand_alt;
        }
    return cfg;
}

} // namespace xibe::ui
