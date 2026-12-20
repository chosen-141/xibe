#include "xibe/tool/detach.hpp"

#include <map>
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
    return reg().with(cap, [](Map& m, std::string id) {
        auto it = m.find(id);
        return it != m.end() && it->second.request_stop();
    }, id);
}

} // namespace xibe::tools::detach
