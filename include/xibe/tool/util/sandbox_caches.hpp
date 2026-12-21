#pragma once
// xibe::tools::util::sandbox_caches -- where boxed commands keep toolchain
// caches, and the variables that point each toolchain there.
//
// Inside the box $HOME is read-only and /tmp is a fresh tmpfs per command, so
// every toolchain whose cache lives under $HOME broke there:
//
//   go test     "failed to initialize build cache at ~/.cache/go-build:
//               permission denied" -- every Go build and test, every time
//   npm, cargo  could not write their caches or registries
//   gradle, mvn could not write ~/.gradle / ~/.m2
//
// and a model that tried GOCACHE=/tmp/x got a cache that vanished with the
// command, so each `go test` rebuilt the standard library and re-downloaded
// every module. Measured against a headless worker on a Go repository: the
// agent spent its turns fighting the cache instead of the bug.
//
// The host's own caches stay out of reach on purpose. A boxed command that
// could write ~/.cache/go-build could plant a build result that the NEXT
// unboxed `go build` links, which is a way out of the box. So boxed commands
// get their own: one directory per project on the host, written only from
// inside the box and read by nothing outside it, kept between commands and
// between runs. Per PROJECT (its git origin when it has one, else its path),
// so a fresh clone of a repository starts warm, while a poisoned cache can
// only reach the project that poisoned it -- which that agent could already
// write.
//
// Go modules are seeded from the host's module download cache, read-only:
// Go checks what it takes from there against go.sum like any download, and a
// module the user already fetched needs no network.
//
// XIBE_SANDBOX_CACHE_DIR moves the parent directory; "off" turns this off.
// Pure helpers here (tested in sandbox_caches_test); sandbox.cpp owns the
// per-process memo and the posture wiring.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace xibe::tools::util::sandbox_caches {

namespace fs = std::filesystem;

// The parent of every project's cache: $XIBE_SANDBOX_CACHE_DIR, else
// ${XDG_CACHE_HOME:-$HOME/.cache}/xibe/sandbox. Empty when turned off, or
// when nothing absolute is known to put it under.
[[nodiscard]] inline fs::path base_dir(const char* override_dir, const char* xdg_cache,
                                       const fs::path& home) {
    if (override_dir && *override_dir) {
        const std::string_view v{override_dir};
        if (v == "off" || v == "0" || v == "none") return {};
        const fs::path p{v};
        return p.is_absolute() ? p.lexically_normal() : fs::path{};
    }
    if (xdg_cache && *xdg_cache && fs::path{xdg_cache}.is_absolute())
        return (fs::path{xdg_cache} / "xibe" / "sandbox").lexically_normal();
    if (home.empty() || !home.is_absolute()) return {};
    return (home / ".cache" / "xibe" / "sandbox").lexically_normal();
}

[[nodiscard]] constexpr std::uint64_t fnv1a(std::string_view s) noexcept {
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (unsigned char c : s) { h ^= c; h *= 0x100000001b3ULL; }
    return h;
}

// The url of [remote "origin"] in a git config's text; empty when absent.
[[nodiscard]] inline std::string origin_url(std::string_view config) {
    auto trim = [](std::string_view s) {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
            s.remove_suffix(1);
        return s;
    };
    bool in_origin = false;
    while (!config.empty()) {
        const auto nl = config.find('\n');
        std::string_view line = trim(config.substr(0, nl));
        config.remove_prefix(nl == std::string_view::npos ? config.size() : nl + 1);
        if (line.starts_with('[')) {
            in_origin = line == "[remote \"origin\"]";
            continue;
        }
        if (!in_origin || !line.starts_with("url")) continue;
        line.remove_prefix(3);
        line = trim(line);
        if (!line.starts_with('=')) continue;
        line.remove_prefix(1);
        return std::string{trim(line)};
    }
    return {};
}

// A project's directory name: its last path component, for a human browsing
// the cache, then a hash of its git origin when it has one (fresh clones of a
// repository share a warm cache), else of its path.
[[nodiscard]] inline std::string key_for(std::string_view workspace, std::string_view origin) {
    std::string name = fs::path{std::string{workspace}}.lexically_normal().filename().string();
    if (name.empty()) name = "root";
    for (auto& c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
              || c == '-' || c == '_' || c == '.'))
            c = '_';
    if (name.size() > 32) name.resize(32);
    if (name.front() == '.') name.front() = '_';   // never a hidden entry
    const std::uint64_t h = fnv1a(origin.empty() ? workspace : origin);
    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex(16, '0');
    for (int i = 15, s = 0; i >= 0; --i, s += 4) hex[static_cast<std::size_t>(i)] = kHex[(h >> s) & 0xf];
    return name + "-" + (origin.empty() ? "p" : "g") + hex;
}

// What the host already has that the box may read: the module download
// cache (seeds GOPROXY) and installed Playwright browsers. Empty: none.
struct HostSide {
    std::string go_downloads;
    std::string playwright;
};

using Env = std::vector<std::pair<std::string, std::string>>;

// The one subdirectory a variable needs to exist before the toolchain runs.
inline constexpr const char* kGoTmp = "go-tmp";

// The variables a boxed command gets for cache directory `dir`. `host(name)`
// reads xibe's own environment (const char*, nullptr when unset). Each
// toolchain is pointed by its own variable, not only XDG_CACHE_HOME: Go and
// pip ignore XDG on macOS, and an inherited GOCACHE beats XDG everywhere.
// Inherited values are replaced: they name host paths the box cannot write.
// GOFLAGS and MAVEN_ARGS are extended, GOPROXY gets the read-only seed in
// front, and an explicit GOPROXY=off stays off.
template <class Lookup>
[[nodiscard]] Env env_for(const fs::path& dir, Lookup&& host, const HostSide& side) {
    Env out;
    auto at = [&](const char* leaf) { return (dir / leaf).string(); };
    auto got = [&](const char* name) -> std::string_view {
        const char* v = host(name);
        return v ? std::string_view{v} : std::string_view{};
    };
    out.emplace_back("XDG_CACHE_HOME", at("xdg"));
    out.emplace_back("GOCACHE", at("go-build"));
    out.emplace_back("GOMODCACHE", at("go-mod"));
    // `go test` and `go run` exec the binary they build in GOTMPDIR, which
    // defaults to /tmp -- and the box's /tmp is not executable, so every test
    // run died with "fork/exec /tmp/go-build.../x.test: permission denied".
    // The directory must exist (sandbox.cpp makes it, kGoTmp).
    out.emplace_back("GOTMPDIR", at(kGoTmp));
    {
        // Module files are read-only by default, so nothing could ever prune
        // the cache; -modcacherw keeps them deletable.
        const std::string_view f = got("GOFLAGS");
        if (f.find("-modcacherw") == std::string_view::npos)
            out.emplace_back("GOFLAGS", f.empty() ? std::string{"-modcacherw"}
                                                  : std::string{f} + " -modcacherw");
    }
    if (const std::string_view proxy = got("GOPROXY"); !side.go_downloads.empty() && proxy != "off") {
        const std::string rest = proxy.empty() ? std::string{"https://proxy.golang.org,direct"}
                                               : std::string{proxy};
        out.emplace_back("GOPROXY", "file://" + side.go_downloads + "," + rest);
    }
    out.emplace_back("PIP_CACHE_DIR", at("pip"));
    out.emplace_back("UV_CACHE_DIR", at("uv"));
    out.emplace_back("npm_config_cache", at("npm"));
    out.emplace_back("YARN_CACHE_FOLDER", at("yarn"));
    out.emplace_back("BUN_INSTALL_CACHE_DIR", at("bun"));
    out.emplace_back("CARGO_HOME", at("cargo"));
    out.emplace_back("GRADLE_USER_HOME", at("gradle"));
    out.emplace_back("SE_CACHE_PATH", at("selenium"));
    {
        const std::string repo = "-Dmaven.repo.local=" + at("m2");
        const std::string_view m = got("MAVEN_ARGS");
        if (m.find("maven.repo.local") == std::string_view::npos)
            out.emplace_back("MAVEN_ARGS", m.empty() ? repo : std::string{m} + " " + repo);
    }
    if (!side.playwright.empty() && got("PLAYWRIGHT_BROWSERS_PATH").empty())
        out.emplace_back("PLAYWRIGHT_BROWSERS_PATH", side.playwright);
    return out;
}

// Removes a cache tree, read-only directories included (Go writes its module
// cache 0555, and remove_all cannot unlink inside a directory it cannot write).
inline void remove_tree(const fs::path& p) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(
             p, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e2;
        if (it->is_directory(e2) && !it->is_symlink(e2))
            fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, e2);
    }
    fs::permissions(p, fs::perms::owner_all, fs::perm_options::add, ec);
    fs::remove_all(p, ec);
}

// Keeps the cache directory from growing without bound when projects come and
// go (an eval that checks out a fresh copy per task makes one per run): drops
// project caches beyond the `keep` most recently used, and any unused for
// `stale`, but never `current` and never one used within `busy` -- another
// session may be building in it. Returns how many it removed.
inline std::size_t prune(const fs::path& base, std::string_view current, std::size_t keep,
                         fs::file_time_type now, std::chrono::seconds busy,
                         std::chrono::seconds stale) {
    std::error_code ec;
    std::vector<std::pair<fs::file_time_type, fs::path>> dirs;
    for (auto it = fs::directory_iterator(base, ec); !ec && it != fs::directory_iterator();
         it.increment(ec)) {
        std::error_code e2;
        const std::string name = it->path().filename().string();
        if (name.empty() || name.front() == '.' || name == current) continue;
        if (!it->is_directory(e2) || it->is_symlink(e2)) continue;
        const auto t = it->last_write_time(e2);
        if (!e2) dirs.emplace_back(t, it->path());
    }
    std::ranges::sort(dirs, [](const auto& a, const auto& b) { return a.first > b.first; });
    std::size_t removed = 0;
    const std::size_t room = keep > 0 ? keep - 1 : 0;   // `current` takes one slot
    for (std::size_t i = 0; i < dirs.size(); ++i) {
        const auto idle = now - dirs[i].first;
        if (idle < busy) continue;
        if (i < room && idle < stale) continue;
        remove_tree(dirs[i].second);
        ++removed;
    }
    return removed;
}

} // namespace xibe::tools::util::sandbox_caches
