// smart_form.cpp — Smart Mode's row model.
//
// Pure: no catalogue lookups, no IO, no chrome. The pane resolves each role
// (which needs the model catalogue and the active provider) and hands the
// resulting labels in; this file only decides what the rows ARE.

#include "xibe/runtime/panel/smart_form.hpp"

#include "xibe/runtime/settings_registry.hpp"   // row ranges
#include "xibe/domain/smart_cost.hpp"           // format_usd

namespace xibe::smart_form {

namespace {

void add_slot(form::Builder& b, const char* id, std::string label,
              const SlotView& v, std::string help) {
    b.pick(id, std::move(label), v.label, std::move(help));
    // Provenance, the same column the embeddings pane uses for
    // "settings.json" / "env: …". A pinned slot is a deliberate user choice;
    // an auto one is the catalogue's pick. Saying which is the difference
    // between "why is it using that model?" and an answer.
    b.origin(v.pinned ? "pinned" : "auto");
}

} // namespace

form::Form build_form(const Inputs& in) {
    form::Builder b{" Smart Mode "};
    // Group-header bookkeeping for the registry walk below. The slot rows are
    // hand-written (they are model pickers, not table rows), so the walk starts
    // fresh and emits its own header.
    bool first = true;
    auto last_group = settings::registry::Group::Sources;
    b.subtitle(!in.enabled
        ? std::string{"every turn goes to the main model"}
        : in.priced_turns == 0
        ? std::string{"routing each turn to the cheapest model that can do it"}
        : "this thread: \xe2\x89\x88" + smart::format_usd(in.spent_usd) + " spent, "
          + (in.saved_usd >= 0.0
                 ? "\xe2\x89\x88" + smart::format_usd(in.saved_usd) + " saved"
                 : "\xe2\x89\x88" + smart::format_usd(-in.saved_usd) + " more")
          + " vs the main model"
          + (in.handed_up == 0 ? std::string{}
             : ", " + std::to_string(in.handed_up)
               + (in.handed_up == 1 ? " turn" : " turns") + " moved up"));

    b.toggle(kFieldEnabled, "Smart Mode", in.enabled,
             "route by role instead of sending everything to one model");
    if (!in.enabled_lock.empty()) b.lock(in.enabled_lock);

    // The slots only mean something while routing is on. Locked rather than
    // hidden: a pane whose contents appear and vanish is disorienting, and the
    // rows are exactly what explains what the switch above would DO.
    const bool live = in.enabled;
    // Short on purpose: it repeats on every row, the switch right above says
    // how to change it, and a long reason squeezed the row labels.
    constexpr const char* kOffReason = "Smart Mode is off";

    add_slot(b, kFieldStrategic, "Strategic", in.strategic,
             "planning, architecture, hard debugging");
    if (!live) b.lock(kOffReason);

    add_slot(b, kFieldImpl, "Implementation", in.implementation,
             "writing and editing code");
    if (!live) b.lock(kOffReason);

    add_slot(b, kFieldUtility, "Utility", in.utility,
             "summaries, titles, cheap mechanical work");
    if (!live) b.lock(kOffReason);

    // ── Advanced: the numeric policy ────────────────────────────────
    // WALKED from the settings registry, exactly as the Retrieval pane walks
    // its half. Label, help, control kind, range, group header, env lock and
    // provenance all come from the row — this pane contributes only "the
    // Settings-owned rows are mine".
    //
    // These were hand-rolled here first: three labels, three help strings and
    // three ranges retyped out of the table that already declared them, plus a
    // second implementation of the env-lock rule. Everything the registry
    // exists to prevent.
    settings::registry::add_rows(b, in.smart, in.env,
                                 settings::registry::Owner::Smart,
                                 in.advanced, first, last_group);

    // The affordance has to be ON SCREEN. Advanced rows are hidden by default,
    // and a key nobody can see is exactly the discoverability failure these
    // knobs were moved out of an env var to fix.
    // Pane-specific note only — the shared key grammar comes from
    // form_config (SSOT). ^E toggles the advanced rows (pane state).
    b.note(in.advanced ? "^E  hide advanced" : "^E  advanced");

    // The policy rows only steer routing, so while routing is off they are
    // locked for the same reason as the slots, and the floor only matters
    // while the main turn is routed at all. An env lock keeps its own
    // (truer) reason.
    form::Form f = b.build();
    auto lock = [&](std::string_view id, const char* why) {
        auto* row = f.find(id);
        if (!row || row->locked) return;
        row->locked = true;
        row->locked_reason = why;
    };
    for (auto& row : f.fields)
        if (!live && row.id.starts_with("smart.")) lock(row.id, kOffReason);
    if (!in.smart.route_main_turn)
        lock("smart.main_turn_floor", "main turn not routed");
    return f;
}

std::optional<smart::ModelRole> role_of_field(std::string_view id) noexcept {
    if (id == kFieldStrategic) return smart::ModelRole::Strategic;
    if (id == kFieldImpl)      return smart::ModelRole::Implementation;
    if (id == kFieldUtility)   return smart::ModelRole::Utility;
    return std::nullopt;
}

std::string_view field_of_role(smart::ModelRole r) noexcept {
    switch (r) {
        case smart::ModelRole::Strategic:      return kFieldStrategic;
        case smart::ModelRole::Implementation: return kFieldImpl;
        case smart::ModelRole::Utility:        return kFieldUtility;
    }
    return kFieldStrategic;
}

void focus_role(form::Form& f, smart::ModelRole r) noexcept {
    const auto id = field_of_role(r);
    for (std::size_t i = 0; i < f.fields.size(); ++i)
        if (f.fields[i].id == id) { f.cursor = static_cast<int>(i); return; }
}

bool enabled_from_form(const form::Form& f, bool fallback) noexcept {
    if (const auto* row = f.find(kFieldEnabled))
        if (const auto* t = std::get_if<form::field::Toggle>(&row->value))
            return t->on;
    return fallback;
}

} // namespace xibe::smart_form
