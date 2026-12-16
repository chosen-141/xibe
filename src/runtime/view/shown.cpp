#include "xibe/runtime/view/shown.hpp"

#include <maya/runtime.hpp>

namespace xibe::ui {

namespace {
// Loop-only, like the frozen-build flag: the window is built inside one
// view() call on the loop thread.
maya::loop_bound<bool> g_agent_pass;
}  // namespace

bool agent_pass() noexcept {
    return g_agent_pass.with([](const bool& v) { return v; });
}

AgentPass::AgentPass() noexcept : prev_(agent_pass()) {
    g_agent_pass.with([](bool& v) { v = true; });
}

AgentPass::~AgentPass() {
    g_agent_pass.with([p = prev_](bool& v) { v = p; });
}

}  // namespace xibe::ui
