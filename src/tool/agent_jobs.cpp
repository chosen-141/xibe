#include "xibe/tool/agent_jobs.hpp"

#include <map>
#include <utility>

namespace xibe::tools::agent_jobs {

namespace {

struct Entry {
    Info                  info;
    std::stop_source      stop;
    std::vector<Message>  transcript;
    std::optional<Origin> origin;   // set_origin: the user may carry it on
};

struct Registry {
    std::map<std::string, Entry> by_id;
    std::uint64_t                rev = 0;
    bool                         delivers = false;   // set_host_delivers
};

// Finished runs kept for the panel (their report, what they were told).
constexpr std::size_t kKeepEnded = 12;
// The live feed is a card's worth, not a transcript.
constexpr std::size_t kFeedMax = 12 * 1024;

maya::guarded<Registry>& reg() {
    static maya::guarded<Registry> r;
    return r;
}

void touch(Registry& r, Entry& e) { e.info.rev = ++r.rev; }

void evict_ended(Registry& r) {
    std::size_t ended = 0;
    for (const auto& [_, e] : r.by_id)
        if (e.info.state != State::Running) ++ended;
    while (ended > kKeepEnded) {
        auto oldest = r.by_id.end();
        for (auto it = r.by_id.begin(); it != r.by_id.end(); ++it) {
            if (it->second.info.state == State::Running) continue;
            if (oldest == r.by_id.end() || it->second.info.ended < oldest->second.info.ended)
                oldest = it;
        }
        if (oldest == r.by_id.end()) break;
        r.by_id.erase(oldest);
        --ended;
    }
}

// Keep the newest bytes, cut on a UTF-8 boundary.
std::string tail_of(std::string s, std::size_t max) {
    if (s.size() <= max) return s;
    std::size_t cut = s.size() - max;
    while (cut < s.size() && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) ++cut;
    return s.substr(cut);
}

Entry* running(Registry& r, const std::string& id) {
    auto it = r.by_id.find(id);
    if (it == r.by_id.end() || it->second.info.state != State::Running) return nullptr;
    return &it->second;
}

}  // namespace

void set_host_delivers(const maya::unlocked& cap, bool on) {
    reg().with(cap, [](Registry& r, bool on) { r.delivers = on; }, on);
}
bool host_delivers(const maya::unlocked& cap) {
    return reg().read(cap, [](const Registry& r) { return r.delivers; });
}

std::stop_token begin(const maya::unlocked& cap, Info info) {
    return reg().with(cap, [](Registry& r, Info info) -> std::stop_token {
        info.state   = State::Running;
        info.started = std::chrono::steady_clock::now();
        info.ended   = {};
        info.report.clear();
        Entry& e = r.by_id[info.id];
        // A resumed session keeps what it was told before: the panel shows
        // one conversation with the agent, not one per run.
        auto notes = std::move(e.info.notes);
        for (auto& n : notes) n.read = true;
        auto transcript = std::move(e.transcript);
        const auto trev = e.info.transcript_rev;
        e      = Entry{};   // its origin too: the runner sets it again
        e.transcript = std::move(transcript);
        info.transcript_rev = trev;
        e.info = std::move(info);
        e.info.notes.insert(e.info.notes.begin(),
                            std::make_move_iterator(notes.begin()),
                            std::make_move_iterator(notes.end()));
        touch(r, e);
        evict_ended(r);
        return e.stop.get_token();
    }, std::move(info));
}

void set_feed(const maya::unlocked& cap, const std::string& id, std::string feed,
              std::vector<ToolUse::Child> children) {
    reg().with(cap, [](Registry& r, std::string id, std::string feed,
                       std::vector<ToolUse::Child> kids) {
        Entry* e = running(r, id);
        if (!e) return;
        e->info.feed     = tail_of(std::move(feed), kFeedMax);
        e->info.children = std::move(kids);
        touch(r, *e);
    }, id, std::move(feed), std::move(children));
}

void set_transcript(const maya::unlocked& cap, const std::string& id, std::vector<Message> messages) {
    reg().with(cap, [](Registry& r, std::string id, std::vector<Message> msgs) {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return;
        it->second.transcript = std::move(msgs);
        ++it->second.info.transcript_rev;
        touch(r, it->second);
    }, id, std::move(messages));
}

std::optional<Transcript> transcript(const maya::unlocked& cap, const std::string& id) {
    return reg().read(cap, [](const Registry& r, std::string id) -> std::optional<Transcript> {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return std::nullopt;
        Transcript t;
        t.rev      = it->second.info.transcript_rev;
        t.messages = it->second.transcript;
        t.live     = it->second.info.state == State::Running;
        for (const auto& n : it->second.info.notes)
            if (!n.read)
                t.queued.push_back(n.from == From::User ? n.text : "(from xibe) " + n.text);
        return t;
    }, id);
}

void set_model(const maya::unlocked& cap, const std::string& id, std::string model) {
    reg().with(cap, [](Registry& r, std::string id, std::string model) {
        Entry* e = running(r, id);
        if (!e || e->info.model == model) return;
        e->info.model = std::move(model);
        touch(r, *e);
    }, id, std::move(model));
}

std::vector<Note> take_unread(const maya::unlocked& cap, const std::string& id) {
    return reg().with(cap, [](Registry& r, std::string id) {
        std::vector<Note> out;
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return out;
        for (auto& n : it->second.info.notes)
            if (!n.read) { n.read = true; out.push_back(n); }
        if (!out.empty()) touch(r, it->second);
        return out;
    }, id);
}

bool has_unread(const maya::unlocked& cap, const std::string& id) {
    return reg().read(cap, [](const Registry& r, std::string id) {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return false;
        for (const auto& n : it->second.info.notes)
            if (!n.read) return true;
        return false;
    }, id);
}

void finish(const maya::unlocked& cap, const std::string& id, State state, std::string report) {
    reg().with(cap, [](Registry& r, std::string id, State state, std::string report) {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return;
        Entry& e = it->second;
        e.info.state  = state;
        e.info.ended  = std::chrono::steady_clock::now();
        e.info.report = std::move(report);
        touch(r, e);
        evict_ended(r);
    }, id, state, std::move(report));
}

Sent steer(const maya::unlocked& cap, const std::string& id, From from, std::string text) {
    return reg().with(cap, [](Registry& r, std::string id, From from, std::string text) {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return Sent::Unknown;
        if (it->second.info.state != State::Running) return Sent::Ended;
        it->second.info.notes.push_back(Note{from, std::move(text), false});
        touch(r, it->second);
        return Sent::Ok;
    }, id, from, std::move(text));
}

bool stop(const maya::unlocked& cap, const std::string& id) {
    return reg().with(cap, [](Registry& r, std::string id) {
        Entry* e = running(r, id);
        if (!e) return false;
        e->stop.request_stop();
        touch(r, *e);
        return true;
    }, id);
}

bool move_to_background(const maya::unlocked& cap, const std::string& id) {
    return reg().with(cap, [](Registry& r, std::string id) {
        Entry* e = running(r, id);
        if (!e || e->info.background) return false;
        e->info.background = true;
        touch(r, *e);
        return true;
    }, id);
}

void set_origin(const maya::unlocked& cap, const std::string& id, Origin origin) {
    reg().with(cap, [](Registry& r, std::string id, Origin o) {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return;
        it->second.origin = std::move(o);
        it->second.info.resumable = true;
        touch(r, it->second);
    }, id, std::move(origin));
}

std::optional<Origin> origin(const maya::unlocked& cap, const std::string& id) {
    return reg().read(cap, [](const Registry& r, std::string id) -> std::optional<Origin> {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return std::nullopt;
        return it->second.origin;
    }, id);
}

std::vector<Info> list(const maya::unlocked& cap) {
    return reg().read(cap, [](const Registry& r) {
        std::vector<Info> out;
        out.reserve(r.by_id.size());
        for (const auto& [_, e] : r.by_id) out.push_back(e.info);
        return out;
    });
}

std::optional<Info> find(const maya::unlocked& cap, const std::string& id) {
    return reg().read(cap, [](const Registry& r, std::string id) -> std::optional<Info> {
        auto it = r.by_id.find(id);
        if (it == r.by_id.end()) return std::nullopt;
        return it->second.info;
    }, id);
}

std::size_t running_in_background(const maya::unlocked& cap) {
    return reg().read(cap, [](const Registry& r) {
        std::size_t n = 0;
        for (const auto& [_, e] : r.by_id)
            if (e.info.state == State::Running && e.info.background) ++n;
        return n;
    });
}

std::uint64_t revision(const maya::unlocked& cap) {
    return reg().read(cap, [](const Registry& r) { return r.rev; });
}

std::uint64_t wait_past(const maya::unlocked& cap, std::uint64_t since,
                        std::chrono::milliseconds d) {
    auto [rev, ok] = reg().wait_with_for(cap, d,
        [](const Registry& r, std::uint64_t s) { return r.rev > s; },
        [](Registry& r, std::uint64_t) { return r.rev; },
        since);
    (void)ok;
    return rev;
}

void reset_for_test(const maya::unlocked& cap) {
    reg().with(cap, [](Registry& r) {
        for (auto& [_, e] : r.by_id) e.stop.request_stop();
        r.by_id.clear();
        ++r.rev;
    });
}

std::string format_notes(const std::vector<Note>& notes) {
    std::string out;
    for (const auto& n : notes) {
        if (!out.empty()) out += "\n\n";
        out += n.from == From::User
            ? std::string{kUserNoteHead} + " Take it into account "
              "from here on; it may change what you should do.]\n"
            : std::string{kAgentNoteHead} + " Take it into account from here on.]\n";
        out += n.text;
    }
    return out;
}

std::string format_elapsed(std::chrono::steady_clock::duration d) {
    const auto s = std::chrono::duration_cast<std::chrono::seconds>(d).count();
    if (s < 0) return "0s";
    if (s >= 3600) return std::to_string(s / 3600) + "h " + std::to_string((s % 3600) / 60) + "m";
    if (s >= 60)   return std::to_string(s / 60) + "m " + std::to_string(s % 60) + "s";
    return std::to_string(s) + "s";
}

}  // namespace xibe::tools::agent_jobs
