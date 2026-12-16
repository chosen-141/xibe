#include "xibe/runtime/view/thread/thread.hpp"

#include "xibe/runtime/view/shown.hpp"
#include "xibe/runtime/view/thread/conversation.hpp"
#include "xibe/runtime/view/thread/welcome_screen.hpp"

namespace xibe::ui {

maya::Thread::Config thread_config(const Model& m) {
    maya::Thread::Config cfg;
    // Inside an agent there is no welcome screen: it is someone else's
    // conversation, and its first frame may land before its transcript.
    if (shown(m).messages.empty() && !viewing_agent(m)) {
        cfg.is_empty = true;
        cfg.welcome  = welcome_screen_config(m);
        return cfg;
    }
    cfg.conversation = conversation_config(m);
    return cfg;
}

} // namespace xibe::ui
