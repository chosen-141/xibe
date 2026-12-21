// nested_instructions.cpp — see xibe/tool/util/nested_instructions.hpp.
#include "xibe/tool/util/nested_instructions.hpp"

#include <algorithm>
#include <fstream>
#include <map>

#include <maya/runtime.hpp>   // maya::snapshot

namespace xibe::tools::util::nested_instructions {

namespace fs = std::filesystem;

namespace {

[[nodiscard]] fs::path canon(const fs::path& p) {
    std::error_code ec;
    auto c = fs::weakly_canonical(p, ec);
    return ec ? p.lexically_normal() : c;
}

// `dir` is `base` or inside it.
[[nodiscard]] bool within(const fs::path& dir, const fs::path& base) {
    auto d = dir.begin();
    for (auto b = base.begin(); b != base.end(); ++b, ++d) {
        if (b->empty()) continue;   // trailing separator
        if (d == dir.end() || *d != *b) return false;
    }
    return true;
}

[[nodiscard]] std::string read_capped(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::string s(kMaxBytes + 1, '\0');
    in.read(s.data(), static_cast<std::streamsize>(s.size()));
    s.resize(static_cast<std::size_t>(in.gcount()));
    bool cut = false;
    if (s.size() > kMaxBytes) {
        std::size_t n = kMaxBytes;
        while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
        s.resize(n);
        cut = true;
    }
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ' || s.back() == '\r' || s.back() == '\t'))
        s.pop_back();
    if (cut) s += "\n[… cut at " + std::to_string(kMaxBytes / 1024) + " KB; read the file for the rest]";
    return s;
}

}  // namespace

std::vector<Found> collect(const fs::path& target, const fs::path& root,
                           const fs::path& cwd, std::unordered_set<std::string>& seen,
                           const std::function<bool(const fs::path&)>& allowed) {
    std::vector<Found> out;
    if (target.empty() || root.empty()) return out;
    const fs::path r = canon(root);
    const fs::path c = cwd.empty() ? r : canon(cwd);
    fs::path t = canon(target.is_relative() ? r / target : target);
    std::error_code ec;
    fs::path dir = fs::is_directory(t, ec) ? t : t.parent_path();
    if (!within(dir, r) || dir == r) return out;

    // Walk up to the root, nearest first; reverse at the end.
    std::vector<Found> nearest_first;
    while (dir != r && within(dir, r) && dir.has_parent_path()) {
        // The prompt carries the nearest instruction file above the cwd.
        if (!within(c, dir)) {
            for (const char* name : kNames) {
                const fs::path f = dir / name;
                if (!fs::is_regular_file(f, ec) || ec) { ec.clear(); continue; }
                const std::string key = f.string();
                if (seen.contains(key)) continue;
                if (allowed && !allowed(f)) continue;
                std::string text = read_capped(f);
                if (text.empty()) continue;
                nearest_first.push_back(Found{f, std::move(text)});
            }
        }
        const fs::path up = dir.parent_path();
        if (up == dir) break;
        dir = up;
    }
    if (nearest_first.size() > kMaxFiles) nearest_first.resize(kMaxFiles);
    for (auto it = nearest_first.rbegin(); it != nearest_first.rend(); ++it) {
        seen.insert(it->file.string());
        out.push_back(std::move(*it));
    }
    return out;
}

std::string format(const std::vector<Found>& found, const fs::path& root) {
    if (found.empty()) return {};
    const fs::path r = canon(root);
    std::string s = "\n\n<system-reminder>\nThis file's folder has its own instructions"
                    " (they apply to files under that folder; a nearer file wins):";
    for (const auto& f : found) {
        std::string rel = f.file.lexically_relative(r).generic_string();
        if (rel.empty() || rel.starts_with("..")) rel = f.file.generic_string();
        s += "\n\n## " + rel + "\n" + f.text;
    }
    s += "\n</system-reminder>";
    return s;
}

std::string for_read(std::string_view reader, const fs::path& target, const fs::path& root,
                     const fs::path& cwd,
                     const std::function<bool(const fs::path&)>& allowed) {
    // Per conversation: the files already handed over. Lock-free; a race
    // between two reads at most hands one file over twice.
    using Seen = std::map<std::string, std::vector<std::string>>;
    static maya::snapshot<Seen> seen_by;
    std::unordered_set<std::string> seen;
    {
        const auto cur = seen_by.load();
        if (const auto it = cur->find(std::string{reader}); it != cur->end())
            seen.insert(it->second.begin(), it->second.end());
    }
    auto found = collect(target, root, cwd, seen, allowed);
    if (found.empty()) return {};
    std::vector<std::string> added;
    for (const auto& f : found) added.push_back(f.file.string());
    seen_by.update([](const Seen& old, const std::string& who, const std::vector<std::string>& add) {
        // Bounded: a long session with many subagents keeps a few hundred
        // short lists at most; drop them all rather than track ages.
        Seen next = old.size() > 512 ? Seen{} : old;
        auto& v = next[who];
        v.insert(v.end(), add.begin(), add.end());
        return next;
    }, std::string{reader}, std::move(added));
    return format(found, root);
}

}  // namespace xibe::tools::util::nested_instructions
