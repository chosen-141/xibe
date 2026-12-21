#include "xibe/tool/detach.hpp"

#include <map>
#include <optional>
#include <utility>

namespace xibe::tools::detach {

namespace {

using Map = std::map<std::string, std::stop_source>;

maya::guarded<Map>& reg() {
    static maya::guarded<Map> r;
    return r;
}

} // namespace

std::stop_token open(const maya::unlocked& cap, const std::string& id) {
    return reg().with(cap, [](Map& m, std::string id) {
        return m.insert_or_assign(std::move(id), std::stop_source{}).first->second.get_token();
    }, id);
}

void close(const maya::unlocked& cap, const std::string& id) {
    reg().with(cap, [](Map& m, std::string id) { m.erase(id); }, id);
}

bool request(const maya::unlocked& cap, const std::string& id) {
    // Copy the source out and stop it after the lock is released:
    // request_stop runs every stop_callback inline, and none may run under
    // this registry's lock.
    auto src = reg().with(cap, [](Map& m, std::string id) -> std::optional<std::stop_source> {
        auto it = m.find(id);
        if (it == m.end()) return std::nullopt;
        return it->second;
    }, id);
    return src && src->request_stop();
}

} // namespace xibe::tools::detach
