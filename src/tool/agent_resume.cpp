// agent_resume.cpp — the user carries a finished subagent on (#156).
//
// Inside a subagent's view the composer talks to it. Once it has finished,
// writing to it is a follow-up: the same `task(session_id, prompt)` call the
// main agent would make, made by the host in the context the run started in
// (agent_jobs::Origin), in the background, so its new report arrives in the
// conversation like any other. The prompt opens with kUserFollowUpHead, so
// the run knows who is asking and the report says so.

#include "xibe/tool/agent_jobs.hpp"

#include <nlohmann/json.hpp>

#include "xibe/tool/registry.hpp"
#include "xibe/tool/tool.hpp"

namespace xibe::tools::agent_jobs {

std::string user_followup_prompt(std::string_view text) {
    return std::string{kUserFollowUpHead}
         + " Carry on from where you left off; your answer is your new report.]\n"
         + std::string{text};
}

std::string resume_by_user(const maya::unlocked& cap, const std::string& id, std::string text) {
    const auto info = find(cap, id);
    if (!info) return "it's no longer in the list";
    if (info->state == State::Running) {
        // It started again meanwhile: then this is just a message to it.
        return steer(cap, id, From::User, std::move(text)) == Sent::Ok
            ? std::string{} : std::string{"it's busy; try again"};
    }
    const auto org = origin(cap, id);
    if (!org || !info->resumable) return "only an agent xibe started can be carried on";
    if (running_in_background(cap) >= kMaxBackground)
        return std::to_string(kMaxBackground)
             + " agents are already running in the background; stop one with x in ^D";

    CallContext ctx;
    ctx.reader          = org->reader;
    ctx.conversation    = org->conversation;
    ctx.workspace       = org->workspace;
    ctx.project         = org->project;
    ctx.extra_roots     = org->extra_roots;
    ctx.commit_trailers = org->commit_trailers;
    const nlohmann::json args = {
        {"session_id", id},
        {"prompt", user_followup_prompt(text)},
        {"background", true},
        {"display_description", info->title},
    };
    auto r = tool::DynamicDispatch::execute(cap, "task", args, ctx);
    if (!r) {
        const std::string& d = r.error().detail;
        if (d.find("unknown session_id") != std::string::npos) return "its conversation wasn't kept";
        return d.empty() ? std::string{"it couldn't start"} : d;
    }
    if (!r->text.starts_with("Started ")) return r->text;
    return {};
}

}  // namespace xibe::tools::agent_jobs
