#pragma once
// backgroundable — which of the main turn's running calls Ctrl+B can move to
// the background (#167). One answer for the key, the reducer and the hint,
// so the hint never offers what the key would refuse.
//
//   shell   still running, and not on_timeout:"kill" (that form runs in the
//           foreground on purpose and has no session to hand off to)
//   task    an attached subagent (not one already started in the background,
//           a steer, or a stop: those return at once)

#include <algorithm>
#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "xibe/runtime/model.hpp"

namespace xibe::ui {

struct Backgroundable {
    const ToolUse* call = nullptr;
    bool           agent = false;   // a subagent, not a shell
    std::chrono::steady_clock::time_point since{};
};

[[nodiscard]] inline bool can_background(const ToolUse& tc) noexcept {
    if (!tc.is_running() || !tc.args.is_object()) return false;
    const auto str = [&](const char* k) -> std::string_view {
        auto it = tc.args.find(k);
        return it != tc.args.end() && it->is_string() ? std::string_view{it->get_ref<const std::string&>()}
                                                      : std::string_view{};
    };
    const auto truthy = [&](const char* k) {
        auto it = tc.args.find(k);
        return it != tc.args.end() && it->is_boolean() && it->get<bool>();
    };
    if (tc.name.value == "shell") return str("on_timeout") != "kill";
    if (tc.name.value == "task")
        return !truthy("background") && !truthy("stop") && str("session_id").empty();
    return false;
}

// The running calls of the main turn (the unfrozen tail) that Ctrl+B would
// move, minus those it already asked to move. Empty while idle or inside a
// subagent's view (that screen's keys talk to the subagent).
[[nodiscard]] inline std::vector<Backgroundable> backgroundable(const Model& m) {
    std::vector<Backgroundable> out;
    if (!m.s.active() || m.ui.agent_view) return out;
    // Walk back through the current turn (to the message that opened it):
    // only its calls can still be running.
    const auto& msgs = m.d.current.messages;
    for (std::size_t i = msgs.size(); i-- > 0;) {
        if (msgs[i].opens_turn()) break;
        for (const auto& tc : msgs[i].tool_calls) {
            if (!can_background(tc)) continue;
            if (std::ranges::find(m.d.detaching, tc.id.value) != m.d.detaching.end()) continue;
            const auto* r = std::get_if<ToolUse::Running>(&tc.status);
            const auto since = r && r->executing_since.time_since_epoch().count() != 0
                ? r->executing_since : tc.started_at();
            out.push_back({&tc, tc.name.value == "task", since});
        }
    }
    return out;
}

// How the toast and the hint name a call: the subagent's description or
// type, or the command's first line, short.
[[nodiscard]] inline std::string background_label(const ToolUse& tc) {
    const auto get = [&](const char* k) -> std::string {
        if (!tc.args.is_object()) return {};
        auto it = tc.args.find(k);
        return it != tc.args.end() && it->is_string() ? it->get<std::string>() : std::string{};
    };
    std::string s = tc.name.value == "task"
        ? (get("display_description").empty() ? get("agent_type") : get("display_description"))
        : get("command");
    if (s.empty()) s = tc.name.value == "task" ? "the subagent" : "the command";
    if (auto nl = s.find('\n'); nl != std::string::npos) s = s.substr(0, nl) + "\xe2\x80\xa6";
    if (s.size() > 40) {
        std::size_t cut = 39;
        while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
        s = s.substr(0, cut) + "\xe2\x80\xa6";
    }
    return s;
}

} // namespace xibe::ui
