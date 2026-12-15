// appearance.cpp — the Appearance pane (theme, density, motion, chrome).
//
// Two surfaces in one view:
//
//   1. The pane itself — a plain form, projected through the shared
//      form_config exactly as Smart Mode and the plugin editor are. No
//      chrome here is appearance-specific; that is the point of the shared
//      layer.
//
//   2. The theme browser — a floating list, rendered OVER the pane rather
//      than instead of it. A theme picker that covers the screen it is
//      restyling asks you to judge a scheme by its name, so this one is
//      deliberately narrow and bottom-anchored: the transcript, the
//      composer and the pane behind it are all repainted in the
//      highlighted scheme, and the list is a caption on its own preview.

#include "panels_prologue.hpp"
#include "xibe/runtime/view/form_panel.hpp"
#include "xibe/runtime/panel/appearance.hpp"
#include "xibe/runtime/view/look.hpp"
#include "xibe/runtime/view/thread/activity_indicator.hpp"
#include "xibe/domain/model_name.hpp"
#include <maya/widget/xibe/activity_indicator.hpp>
#include <maya/widget/xibe/rows.hpp>

namespace xibe::ui {

namespace {

// The browser, floating. Narrow on purpose (kPanelNarrow): every column it
// does not take is a column of real UI left visible in the scheme you are
// looking at.
[[nodiscard]] Element theme_browser(const pn::Appearance& o) {
    const auto& pick = o.pane.picker.picker;

    Panel::Config cfg;
    cfg.title      = " Theme ";
    cfg.accent     = info;
    cfg.min_width  = kPanelNarrow;
    // Half the usual viewport. The list is the smaller half of what is on
    // screen — what it is previewing is the larger.
    cfg.viewport_h = std::max(6, panel_viewport_h() / 2);

    // WINDOWED IN THE CALLER, which is what maya's Panel asks of anyone with
    // a list this long: an `items` body is opaque (never virtualised) and
    // measure_body() caps its row accounting, so handing it all 615 schemes
    // AND a scroll pointer is a contradiction — the panel cannot scroll what
    // it refuses to window. That is the bug this file had: the cursor walked
    // off the bottom while the offset never moved.
    //
    // So we hand it exactly the visible slice and no scroll state at all.
    // The slice comes from the picker, which derives it from the same cursor
    // it clamps — the window provably contains the selection because both
    // are one value, not two that must be kept in agreement.
    const auto win     = pick.visible(cfg.viewport_h);
    const auto visible = pick.visible_entries(cfg.viewport_h);
    cfg.scroll   = nullptr;
    cfg.selected = win.cursor;

    cfg.header.push_back(filter_header(pick.query()));
    cfg.header.push_back(ui::pane::Rule{});

    if (visible.empty()) {
        cfg.prebuilt.push_back(ui::pane::Empty{"no scheme matches"});
    } else {
        cfg.items.reserve(visible.size());
        for (const std::string* name_p : visible) {
            const std::string& name = *name_p;
            Panel::Item row;
            // The empty name IS native — the terminal's own colours, and the
            // only choice correct on a light terminal, a 16-colour terminal
            // and a monochrome one alike. It says so, because "native" on
            // its own reads like just another scheme.
            const bool is_native = name.empty();
            row.leading       = is_native ? "native" : name;
            row.leading_style = is_native ? fg_bold(fg) : fg_of(fg);
            if (is_native) {
                row.trailing       = "your terminal's own colours";
                row.trailing_style = fg_dim(muted);
            }
            // The palette itself, which is the thing the row is actually
            // about. A name is the least informative property of a colour
            // scheme — "Rose Pine Dawn" does not tell you it is light, and
            // "Spacedust" does not tell you it is warm — so the six slots
            // that most characterise a scheme are painted next to it: the
            // three accents you see constantly, then the status hues.
            //
            // native is deliberately left blank. Its colours are whatever
            // the terminal's are, so a swatch would be a claim maya cannot
            // make; the trailing text says that in words instead.
            if (!is_native) {
                if (const maya::Theme* t = ui_prefs::find_scheme(name)) {
                    row.swatch = {t->primary, t->accent, t->info,
                                  t->success, t->warning, t->error};
                }
            }
            if (!pick.query().empty() && !is_native) {
                auto fm = fuzzy::score(name, pick.query());
                if (fm.matched()) { row.highlight = std::move(fm.positions);
                                    row.highlight_fg = highlight; }
            }
            cfg.items.push_back(std::move(row));
        }
    }

    cfg.footer.push_back(ui::pane::Rule{});
    cfg.footer.push_back(ui::pane::Help{"Moving applies it \xe2\x80\x94 you are looking at the preview."});
    cfg.footer.push_back(key_hints({
        {ui::mark::updown, "preview", 5},   // ↑↓
        {"Enter", "keep", 3},
        {"Esc", "revert", 4},
    }));

    return Panel{std::move(cfg)}.build();
}

// The thinking-animation browser. Same floating list as the theme browser;
// its footer plays the highlighted style (the reducer applies it on every
// move, and the view publishes it before drawing), so each name is judged by
// watching it rather than by its description.
[[nodiscard]] Element thinking_browser(const pn::Appearance& o, maya::Color accent) {
    const auto& pick = o.pane.anim.picker;

    Panel::Config cfg;
    cfg.title      = " Thinking animation ";
    cfg.accent     = info;
    cfg.min_width  = kPanelNarrow;
    cfg.viewport_h = std::max(6, panel_viewport_h() / 2);

    const auto win     = pick.visible(cfg.viewport_h);
    const auto visible = pick.visible_entries(cfg.viewport_h);
    cfg.scroll   = nullptr;
    cfg.selected = win.cursor;

    cfg.header.push_back(filter_header(pick.query()));
    cfg.header.push_back(ui::pane::Rule{});

    if (visible.empty()) {
        cfg.prebuilt.push_back(ui::pane::Empty{"no animation matches"});
    } else {
        cfg.items.reserve(visible.size());
        for (const std::string* name_p : visible) {
            const auto& t = maya::look::kThinkings[maya::look::thinking_index(*name_p)];
            Panel::Item row;
            row.leading        = *name_p;
            row.leading_style  = fg_of(fg);
            row.trailing       = std::string{t.blurb};
            row.trailing_style = fg_dim(muted);
            if (!pick.query().empty()) {
                auto fm = fuzzy::score(*name_p, pick.query());
                if (fm.matched()) { row.highlight = std::move(fm.positions);
                                    row.highlight_fg = highlight; }
            }
            cfg.items.push_back(std::move(row));
        }
    }

    cfg.footer.push_back(ui::pane::Rule{});
    // The preview: the real indicator, drawn exactly as it appears above the
    // composer. It schedules its own next frame, so it animates while open.
    maya::ActivityIndicator::Config ind;
    ind.edge_color = accent;
    ind.words      = activity_indicator_words();
    ind.seed       = 1;
    cfg.footer.push_back(maya::ActivityIndicator{std::move(ind)}.build());
    cfg.footer.push_back(key_hints({
        {ui::mark::updown, "preview", 5},   // ↑↓
        {"Enter", "keep", 3},
        {"Esc", "revert", 4},
    }));

    return Panel{std::move(cfg)}.build();
}

}  // namespace

Element appearance_panel(const Model& m) {
    auto* o = m.ui.panel.get<pn::Appearance>();
    if (!o) return maya::Panel::empty();
    using B = pn::AppearancePane::Browsing;
    if (o->pane.browsing == B::Theme) return theme_browser(*o);
    if (o->pane.browsing == B::Thinking)
        return thinking_browser(*o, model_name::decode(m.d.model_id.value).color);
    return maya::Panel{form_config(o->pane.form, info,
                                   &m.ui.appearance_scroll,
                                   panel_viewport_h(),
                                   panel_terminal_cols())}.build();
}

}  // namespace xibe::ui
