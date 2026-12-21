// unrun_work — see include/xibe/tool/unrun_work.hpp.

#include "xibe/tool/unrun_work.hpp"

#include "xibe/domain/run_claims.hpp"
#include "xibe/tool/registry.hpp"
#include "xibe/tool/spec.hpp"

namespace xibe::tools {

namespace {

bool executes(const ToolUse& tc) {
    const auto def = find(tc.name.value);
    EffectSet eff = def ? def->effects : EffectSet{};
    if (const auto* sp = spec::lookup(tc.name.value)) eff = sp->effects;
    return eff.has(Effect::Exec);
}

}  // namespace

std::string unrun_work_note(const std::vector<Message>& messages, std::size_t from,
                            std::string_view answer) {
    const auto claim = run_claims::works_claim(answer);
    if (claim.empty()) return {};

    std::vector<std::string> commands;   // owns what the Ran views point at
    std::vector<const ToolUse*> calls;
    for (std::size_t i = from; i < messages.size(); ++i)
        for (const auto& tc : messages[i].tool_calls)
            if (tc.is_terminal() && executes(tc)) calls.push_back(&tc);
    commands.reserve(calls.size());
    std::vector<run_claims::Ran> runs;
    runs.reserve(calls.size());
    for (const auto* tc : calls) {
        std::string cmd;
        if (tc->args.is_object()) {
            if (const auto it = tc->args.find("command");
                it != tc->args.end() && it->is_string())
                cmd = it->get<std::string>();
            else
                cmd = tc->args.dump();
        }
        commands.push_back(std::move(cmd));
        runs.push_back({commands.back(), tc->output()});
    }
    const auto missing = run_claims::never_found(runs.data(), runs.size());
    if (missing.empty()) return {};

    return "[xibe] Your answer says it works (\"" + claim + "\"), but `" + missing
         + "` was not found in this environment, so nothing ever ran it. Before you "
           "finish, re-read the logic that claim rests on across files (shared values, "
           "units, clocks, names), not only that files exist and parse, and fix what you "
           "find. Then rewrite your final answer: say it was checked by reading the code, "
           "not by running it, don't call it working or playable, and name the command "
           "that would check it.";
}

}  // namespace xibe::tools
