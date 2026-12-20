#pragma once
// detach — "stop waiting on this call" (#167).
//
// The main turn's tool calls each get a stop_source here while they run.
// Ctrl+B trips it; the tool reads the matching token (CallContext::
// background) and, if it can carry on alone, hands itself off and returns:
// a shell to a background session (mcp-cpp), an attached subagent to a
// background run (agent_jobs). A tool that can't just ignores it.
//
// Keyed by tool-call id. One leaf lock over a small map; nothing is held
// across a tool.

#include <stop_token>
#include <string>

#include <maya/runtime.hpp>

namespace xibe::tools::detach {

// Register a running call. The token stops when request() is called for it.
[[nodiscard]] std::stop_token open(const maya::unlocked& cap, const std::string& id);
// The call returned: forget it.
void close(const maya::unlocked& cap, const std::string& id);
// Ask the call to move to the background. False when it isn't running.
bool request(const maya::unlocked& cap, const std::string& id);

// open() + close() for the life of a scope.
class Scope {
public:
    Scope(const maya::unlocked& cap, std::string id)
        : cap_(cap), id_(std::move(id)), token_(open(cap_, id_)) {}
    ~Scope() { close(cap_, id_); }
    Scope(const Scope&)            = delete;
    Scope& operator=(const Scope&) = delete;
    [[nodiscard]] std::stop_token token() const noexcept { return token_; }
private:
    const maya::unlocked& cap_;
    std::string           id_;
    std::stop_token       token_;
};

} // namespace xibe::tools::detach
