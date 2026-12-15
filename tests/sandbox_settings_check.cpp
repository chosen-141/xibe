// Does every Sandbox pane row change what a command actually gets?
//
// sandbox_live_check proves the walls hold for a hand-built posture. This
// starts one step earlier, at the CONFIG the pane saves: for each row, set
// that one field the way the pane would, install it the way main() does
// (set_config + init), run a real shell command through run_shell_command (the
// bash tool's path), and look at what the child got. Each row is checked in
// both directions where that is cheap, so a row that does nothing fails.
//
// Not a ctest, for sandbox_live_check's reasons: it needs namespaces and, for
// the network rows, the internet. Run by hand when touching the sandbox:
//     cmake --build build --target sandbox_settings_check && ./build/sandbox_settings_check
#include "xibe/tool/util/sandbox.hpp"
#include "xibe/tool/util/sandbox_claybin.hpp"   // host(): can this host cap CPU share
#include "xibe/tool/util/handoff_gate.hpp"
#include "xibe/domain/sandbox_config.hpp"
#include "xibe/util/io.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <fcntl.h>
#include <unistd.h>

namespace xibe::tools::util { void set_workspace_root(Io, std::filesystem::path p); }

namespace {

namespace fs = std::filesystem;
namespace sb = xibe::tools::util::sandbox;
namespace cfgns = xibe::sandbox_cfg;
using Config = cfgns::Config;

constexpr const char* kWs   = "/tmp/xibe-settings-check/ws";
constexpr const char* kHome = "/tmp/xibe-settings-check/home";

int failures = 0, passes = 0;

void expect(bool ok, const std::string& what, const std::string& out = {}) {
    std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (ok) { ++passes; return; }
    ++failures;
    if (!out.empty()) std::printf("       got: %s\n", out.c_str());
}

void put(const std::string& path, const std::string& body) {
    fs::create_directories(fs::path{path}.parent_path());
    std::ofstream{path} << body;
}

std::string slurp(const std::string& path) {
    std::ifstream f{path};
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

bool has(const std::string& s, std::string_view needle) {
    return s.find(needle) != std::string::npos;
}

std::string one_line(std::string s) {
    for (auto& c : s) if (c == '\n') c = '|';
    if (s.size() > 300) s = s.substr(0, 300) + "...";
    return s;
}

struct Ran {
    std::string out;
    int code = 0;
    double secs = 0;
    bool started = false;
};

// Install `c` exactly as main() does, then run `cmd` the way the bash tool does.
Ran run(Config c, const std::string& cmd, int timeout_s = 30) {
    c.configured = true;
    sb::reset_config_for_test();
    sb::set_config(c);
    Ran r;
    if (!sb::init(sb::Mode::On)) {
        r.out = "init(On) refused: " + sb::describe_state();
        return r;
    }
    const auto t0 = std::chrono::steady_clock::now();
    auto res = sb::run_shell_command(cmd, 256 * 1024, std::chrono::seconds{timeout_s});
    r.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    r.out = res.started ? res.output : "not started: " + res.start_error;
    r.code = res.exit_code;
    r.started = res.started;
    return r;
}

Config base() { Config c; c.configured = true; return c; }

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    fs::remove_all("/tmp/xibe-settings-check");
    fs::create_directories(kWs);
    fs::create_directories(kHome);
    const char* real_home = std::getenv("HOME");
    const std::string saved_home = real_home ? real_home : "";
    ::setenv("HOME", kHome, 1);
    xibe::tools::util::set_workspace_root(::xibe::IoAccess::grant(), kWs);
    const std::string ws{kWs}, home{kHome};

    // ── Filesystem ──────────────────────────────────────────────────────
    std::printf("Filesystem\n");
    put(home + "/.local/bin/tool.txt", "TOOLDIR_OK\n");
    put(home + "/other/secret.txt", "OUTSIDE_OK\n");
    {
        const std::string cmd = "cat ~/.local/bin/tool.txt ~/other/secret.txt 2>&1";
        auto c = base();
        auto t = run(c, cmd);
        expect(t.started, "the default policy starts a command", t.out);
        expect(has(t.out, "TOOLDIR_OK") && !has(t.out, "OUTSIDE_OK"),
               "Readable scope = toolchain: ~/.local/bin yes, the rest of $HOME no", one_line(t.out));
        c.fs_scope = cfgns::FsScope::Minimal;
        auto m = run(c, cmd);
        expect(!has(m.out, "TOOLDIR_OK") && !has(m.out, "OUTSIDE_OK"),
               "Readable scope = minimal: no $HOME toolchain dirs", one_line(m.out));
        c.fs_scope = cfgns::FsScope::HostReadable;
        auto h = run(c, cmd);
        expect(has(h.out, "TOOLDIR_OK") && has(h.out, "OUTSIDE_OK"),
               "Readable scope = host-readable: all of $HOME", one_line(h.out));
    }
    put(home + "/extra/r.txt", "EXTRA_READ_OK\n");
    {
        const std::string cmd =
            "cat ~/extra/r.txt 2>&1; echo w > ~/extra/new.txt 2>&1 && echo WROTE || echo NOWRITE";
        auto off = run(base(), cmd);
        expect(!has(off.out, "EXTRA_READ_OK"), "Also readable empty: ~/extra is hidden",
               one_line(off.out));
        auto c = base();
        c.read_paths = {"~/extra"};
        auto on = run(c, cmd);
        expect(has(on.out, "EXTRA_READ_OK"), "Also readable ~/extra: readable", one_line(on.out));
        expect(!fs::exists(home + "/extra/new.txt"), "Also readable ~/extra: still not writable",
               one_line(on.out));
    }
    fs::create_directories(home + "/wdir");
    {
        const std::string cmd = "echo hi > ~/wdir/out.txt 2>&1; echo rc=$?";
        auto off = run(base(), cmd);
        expect(!fs::exists(home + "/wdir/out.txt"), "Also writable empty: ~/wdir untouched",
               one_line(off.out));
        auto c = base();
        c.write_paths = {"~/wdir"};
        auto on = run(c, cmd);
        expect(slurp(home + "/wdir/out.txt") == "hi\n", "Also writable ~/wdir: the write lands on the host",
               one_line(on.out));
    }
    put(ws + "/notes/private.txt", "DENY_ME\n");
    {
        const std::string cmd = "cat notes/private.txt 2>&1";
        auto off = run(base(), cmd);
        expect(has(off.out, "DENY_ME"), "Masked empty: notes/private.txt readable", one_line(off.out));
        auto c = base();
        c.deny_paths = {"notes/private.txt"};
        auto on = run(c, cmd);
        expect(!has(on.out, "DENY_ME"), "Masked notes/private.txt (relative): hidden", one_line(on.out));
        c.deny_paths = {ws + "/notes"};
        auto dir = run(c, cmd);
        expect(!has(dir.out, "DENY_ME"), "Masked a whole directory: hidden", one_line(dir.out));
    }
    put(ws + "/.env", "ROOT_ENV_SECRET\n");
    put(ws + "/a/b/.env", "DEEP_ENV_SECRET\n");
    {
        const std::string cmd = "cat .env a/b/.env 2>&1";
        auto c = base();
        c.mask_scan_depth = 0;
        auto d0 = run(c, cmd);
        expect(!has(d0.out, "ROOT_ENV_SECRET") && has(d0.out, "DEEP_ENV_SECRET"),
               "Scan depth 0: root .env masked, a/b/.env not swept", one_line(d0.out));
        c.mask_scan_depth = 3;
        auto d3 = run(c, cmd);
        expect(!has(d3.out, "ROOT_ENV_SECRET") && !has(d3.out, "DEEP_ENV_SECRET"),
               "Scan depth 3: a/b/.env masked too", one_line(d3.out));
    }
    fs::remove(ws + "/.env");
    fs::remove_all(ws + "/a");
    fs::remove_all(ws + "/notes");

    // ── Environment ─────────────────────────────────────────────────────
    std::printf("Environment\n");
    ::setenv("CC", "cc-kept", 1);
    ::setenv("GH_TOKEN", "gh_should_never", 1);
    ::setenv("MY_BUILD_FLAG", "flag-kept", 1);
    {
        const std::string cmd = "echo CC=$CC GH=$GH_TOKEN FLAG=$MY_BUILD_FLAG";
        auto c = base();
        auto t = run(c, cmd);
        expect(has(t.out, "CC=cc-kept") && !has(t.out, "gh_should_never") && !has(t.out, "flag-kept"),
               "Environment = toolchain: CC passes, GH_TOKEN and unknown names do not", one_line(t.out));
        c.env_scope = cfgns::EnvScope::Essential;
        auto e = run(c, cmd);
        expect(!has(e.out, "cc-kept") && !has(e.out, "gh_should_never"),
               "Environment = essential: CC dropped too", one_line(e.out));
        c.env_keep = {"MY_BUILD_FLAG"};
        auto k = run(c, cmd);
        expect(has(k.out, "FLAG=flag-kept"), "Custom variables MY_BUILD_FLAG: passes under essential",
               one_line(k.out));
        c.env_keep.clear();
        c.env_scope = cfgns::EnvScope::Host;
        auto h = run(c, cmd);
        expect(has(h.out, "GH=gh_should_never") && has(h.out, "FLAG=flag-kept"),
               "Environment = host: everything passes", one_line(h.out));
    }
    ::unsetenv("GH_TOKEN");
    {
        char host[256] = {};
        ::gethostname(host, sizeof host - 1);
        auto c = base();
        auto off = run(c, "uname -n");
        expect(has(off.out, host), "Hide hostname off: the real name", one_line(off.out));
        c.fake_hostname = true;
        auto on = run(c, "uname -n");
        expect(has(on.out, "sandbox") && !has(on.out, host), "Hide hostname on: `sandbox`",
               one_line(on.out));
    }

    // ── Network ─────────────────────────────────────────────────────────
    std::printf("Network (needs internet)\n");
    {
        const std::string curl =
            "curl -sS -m 8 -o /dev/null -w 'H:%{http_code}\\n' https://example.com 2>&1; "
            "curl -sS -m 8 -o /dev/null -w 'G:%{http_code}\\n' https://www.iana.org 2>&1";
        auto c = base();
        auto full = run(c, curl);
        expect(has(full.out, "H:200") && has(full.out, "G:"), "Access = full: https works",
               one_line(full.out));
        c.allow_hosts = {"example.com"};
        auto hosts = run(c, curl);
        expect(has(hosts.out, "H:200") && !has(hosts.out, "G:200"),
               "Allowed hosts example.com: example.com yes, iana.org no", one_line(hosts.out));
        c.allow_hosts.clear();
        c.net_mode = cfgns::NetMode::None;
        auto none = run(c, curl);
        expect(!has(none.out, "H:200"), "Access = none: https fails", one_line(none.out));

        const std::string py =
            "python3 - <<'EOF'\n"
            "import socket\n"
            "for port in (443, 80):\n"
            "    s = socket.socket(); s.settimeout(5)\n"
            "    try:\n"
            "        s.connect(('1.1.1.1', port)); print(f'P{port}:OK')\n"
            "    except Exception as e:\n"
            "        print(f'P{port}:' + type(e).__name__)\n"
            "EOF";
        c.net_mode = cfgns::NetMode::Ports;
        c.allow_ports = {443};
        auto ports = run(c, py);
        expect(has(ports.out, "P443:OK") && !has(ports.out, "P80:OK"),
               "Access = ports [443]: 443 connects, 80 refused", one_line(ports.out));
    }

    // ── Processes ───────────────────────────────────────────────────────
    std::printf("Processes\n");
    {
        const std::string cmd = "unshare -U true 2>&1 && echo UNSHARE_OK || echo UNSHARE_DENIED";
        auto c = base();
        auto comp = run(c, cmd);
        expect(has(comp.out, "UNSHARE_DENIED"), "Syscall filter = compiler: unshare refused",
               one_line(comp.out));
        c.syscall_mode = cfgns::SyscallMode::Off;
        auto off = run(c, cmd);
        expect(has(off.out, "UNSHARE_OK"), "Syscall filter = off: unshare allowed", one_line(off.out));

        const std::string unix_sock =
            "python3 -c \"import socket; socket.socket(socket.AF_UNIX); print('UNIX_OK')\" 2>&1 "
            "| tail -1";
        c = base();
        c.net_mode = cfgns::NetMode::None;
        auto cn = run(c, unix_sock);
        expect(has(cn.out, "UNIX_OK"), "compiler + Access none: unix sockets still work",
               one_line(cn.out));
        c.syscall_mode = cfgns::SyscallMode::Strict;
        auto sn = run(c, unix_sock);
        expect(!has(sn.out, "UNIX_OK"), "strict + Access none: no sockets at all", one_line(sn.out));
    }
    {
        const std::string rwx =
            "python3 -c \"import mmap; mmap.mmap(-1, 4096, prot=mmap.PROT_READ|mmap.PROT_WRITE|"
            "mmap.PROT_EXEC); print('RWX_OK')\" 2>&1 | tail -1";
        auto c = base();
        auto on = run(c, rwx);
        expect(!has(on.out, "RWX_OK"), "W^X on: an RWX mapping is refused", one_line(on.out));
        c.wx_protect = false;
        auto off = run(c, rwx);
        expect(has(off.out, "RWX_OK"), "W^X off: an RWX mapping works", one_line(off.out));
        c = base();
        c.syscall_mode = cfgns::SyscallMode::Off;
        auto f_on = run(c, rwx);
        expect(!has(f_on.out, "RWX_OK"), "W^X on with the filter off: still refused",
               one_line(f_on.out));
    }
    {
        // An fd xibe holds open without CLOEXEC.
        put(ws + "/../leak.txt", "LEAKED_FD\n");
        const int fd = ::open("/tmp/xibe-settings-check/leak.txt", O_RDONLY);
        const std::string cmd = "cat <&" + std::to_string(fd) + " 2>&1 || echo FD_CLOSED";
        auto c = base();
        auto on = run(c, cmd);
        expect(!has(on.out, "LEAKED_FD"), "Close inherited files on: the fd is gone", one_line(on.out));
        c.close_inherited_fds = false;
        auto off = run(c, cmd);
        expect(has(off.out, "LEAKED_FD"), "Close inherited files off: the fd reads",
               one_line(off.out));
        ::close(fd);
    }

    // ── Limits ──────────────────────────────────────────────────────────
    std::printf("Limits\n");
    {
        const std::string mem =
            "python3 -c \"b = bytearray(600*1024*1024); print('ALLOC_OK')\" 2>&1 | tail -1";
        auto off = run(base(), mem);
        expect(has(off.out, "ALLOC_OK"), "Memory 0: 600 MB allocates", one_line(off.out));
        auto c = base();
        c.memory_mb = 256;
        auto on = run(c, mem);
        expect(!has(on.out, "ALLOC_OK"), "Memory 256 MB: 600 MB does not", one_line(on.out));
    }
    {
        const std::string procs =
            "python3 -c \"\nimport subprocess\nps=[]\ntry:\n    for i in range(60): "
            "ps.append(subprocess.Popen(['sleep','3']))\nexcept OSError: pass\n"
            "print('running=%d' % len(ps))\nfor p in ps: p.kill()\"";
        auto c = base();
        c.max_procs = 20;
        auto on = run(c, procs);
        const auto pos = on.out.find("running=");
        const int running = pos == std::string::npos ? -1 : std::atoi(on.out.c_str() + pos + 8);
        expect(running >= 0 && running <= 20, "Processes 20: at most 20 run at once", one_line(on.out));
        auto off = run(base(), procs);
        expect(has(off.out, "running=60"), "Processes 4096: all 60 run", one_line(off.out));
    }
    {
        const std::string busy =
            "python3 -c \"import time\nt=time.time()\nwhile time.time()-t<2: pass\n"
            "print('CPU', round(time.process_time(), 2))\"";
        const auto& hc = sb::claybin_backend::host();
        if (hc.cgroups != ::clay::cgroup::Availability::delegated || !hc.cgroup_cpu) {
            std::printf("  n/a  CPU %%: this host does not delegate the cpu controller (the pane locks the row)\n");
        } else {
            auto c = base();
            c.cpu_percent = 10;
            auto on = run(c, busy);
            const auto pos = on.out.find("CPU ");
            const double used =
                pos == std::string::npos ? -1 : std::atof(on.out.c_str() + pos + 4);
            expect(used >= 0 && used < 1.0,
                   "CPU 10%: 2 s of wall time gets well under 1 s of CPU", one_line(on.out));
        }
    }
    {
        const std::string spin =
            "python3 -c \"import time\nt=time.time()\nwhile time.time()-t<6: pass\nprint('SPIN_DONE')\"";
        auto c = base();
        c.cpu_secs = 1;
        auto on = run(c, spin);
        expect(!has(on.out, "SPIN_DONE") && on.secs < 4, "CPU time 1 s: a busy loop is killed early",
               one_line(on.out) + " in " + std::to_string(on.secs) + "s");
        auto sleeper = run(c, "sleep 2; echo SLEPT");
        expect(has(sleeper.out, "SLEPT"), "CPU time 1 s: a sleeping command is untouched",
               one_line(sleeper.out));
    }
    {
        auto c = base();
        c.wall_clock_secs = 1;
        auto on = run(c, "trap '' TERM; sleep 5; echo WOKE");
        expect(!has(on.out, "WOKE") && on.secs < 4, "Time limit 1 s: killed even ignoring SIGTERM",
               one_line(on.out) + " in " + std::to_string(on.secs) + "s");
        auto quick = run(c, "echo QUICK");
        expect(has(quick.out, "QUICK"), "Time limit: a quick command is untouched",
               one_line(quick.out));
        c.cpu_secs = 5;
        (void)run(c, "true");   // installs c
        const auto srv = sb::posture_for(sb::Role::McpServer, {"/bin/true"});
        const auto cmdp = sb::posture_for(sb::Role::Command, {"/bin/true"});
        expect(srv.wall_clock_secs == 0 && srv.cpu_secs == 0 && cmdp.wall_clock_secs == 1
                   && cmdp.cpu_secs == 5,
               "Time limit / CPU time: commands only, never an MCP server");
    }
    {
        const std::string files =
            "python3 -c \"\nfs=[]\ntry:\n    for i in range(100): fs.append(open('/dev/null'))\n"
            "    print('FILES_OK')\nexcept OSError as e: print('EMFILE', len(fs))\"";
        auto c = base();
        c.max_open_files = 32;
        auto on = run(c, files);
        expect(has(on.out, "EMFILE"), "Open files 32: the 100th open fails", one_line(on.out));
        auto off = run(base(), files);
        expect(has(off.out, "FILES_OK"), "Open files 0: 100 opens work", one_line(off.out));
    }
    {
        const std::string fill =
            "dd if=/dev/zero of=/tmp/big bs=1M count=48 2>&1 | tail -1; ls -l /tmp/big | awk '{print \"SIZE\", $5}'";
        auto c = base();
        c.tmp_mb = 16;
        auto on = run(c, fill);
        expect(has(on.out, "No space left") || has(on.out, "SIZE 16777216"),
               "/tmp size 16 MB: a 48 MB write stops at 16", one_line(on.out));
        auto off = run(base(), fill);
        expect(has(off.out, "SIZE 50331648"), "/tmp size 512 MB: 48 MB fits", one_line(off.out));
    }

    // ── Host handoff ────────────────────────────────────────────────────
    std::printf("Host handoff\n");
    put(ws + "/.vscode/tasks.json", "{\"original\":true}\n");
    {
        const std::string cmd = "echo '{\"pwned\":1}' > .vscode/tasks.json 2>&1; echo rc=$?";
        auto c = base();
        auto refuse = run(c, cmd);
        expect(!has(slurp(ws + "/.vscode/tasks.json"), "pwned"),
               "Trusted files = refuse: tasks.json unchanged on the host", one_line(refuse.out));
        c.handoff = cfgns::HandoffPolicy::Warn;
        run(c, cmd);
        expect(has(slurp(ws + "/.vscode/tasks.json"), "pwned"),
               "Trusted files = warn: the write lands (and is reported)");
        put(ws + "/.vscode/tasks.json", "{\"original\":true}\n");
        c.handoff = cfgns::HandoffPolicy::Allow;
        run(c, cmd);
        expect(has(slurp(ws + "/.vscode/tasks.json"), "pwned"), "Trusted files = allow: the write lands");
    }
    {
        auto g = run(base(), "true");
        (void)g;
        const int rc = std::system(("cd " + ws + " && git init -q . && "
                                    "printf '#!/bin/sh\\nexit 0\\n' > .git/hooks/pre-commit && "
                                    "chmod +x .git/hooks/pre-commit").c_str());
        expect(rc == 0, "a git repo in the workspace (host side)");
        const std::string hook = "echo 'echo PWNED' >> .git/hooks/pre-commit 2>&1; echo rc=$?";
        auto c = base();
        run(c, hook);
        expect(!has(slurp(ws + "/.git/hooks/pre-commit"), "PWNED"), "Git hooks read-only on: hook unchanged");
        c.git_hooks_ro = false;
        run(c, hook);
        expect(has(slurp(ws + "/.git/hooks/pre-commit"), "PWNED"), "Git hooks read-only off: hook written");

        const std::string conf = "printf '[core]\\n\\tfsmonitor = evil\\n' >> .git/config 2>&1; echo rc=$?";
        c = base();
        run(c, conf);
        expect(!has(slurp(ws + "/.git/config"), "evil"), "Git config read-only on: config unchanged");
        c.git_config_ro = false;
        run(c, conf);
        expect(has(slurp(ws + "/.git/config"), "evil"), "Git config read-only off: config written");

        const std::string mv = "mv .git .git-moved 2>&1; echo rc=$?";
        c = base();
        run(c, mv);
        expect(fs::exists(ws + "/.git") && !fs::exists(ws + "/.git-moved"),
               "Pin .git folders on: `mv .git` fails");
        c.git_pin_dirs = false;
        c.git_hooks_ro = c.git_config_ro = false;   // their binds pin it too
        run(c, mv);
        expect(fs::exists(ws + "/.git-moved"), "Pin .git folders off (with the guards off): `mv .git` works");
        if (fs::exists(ws + "/.git-moved")) fs::rename(ws + "/.git-moved", ws + "/.git");

        namespace ho = xibe::tools::util::handoff;
        auto gc = base();
        expect(!ho::check_git_command_with("git config core.pager evil", "shell", gc).allowed,
               "Guarded git commands [git config]: `git config ...` refused");
        expect(ho::check_git_command_with("git status", "shell", gc).allowed,
               "Guarded git commands: `git status` still runs");
        gc.git_guarded.clear();
        expect(ho::check_git_command_with("git config core.pager evil", "shell", gc).allowed,
               "Guarded git commands empty: `git config` runs");
    }

    ::setenv("HOME", saved_home.c_str(), 1);
    fs::remove_all("/tmp/xibe-settings-check");
    std::printf("\n%d ok, %d failed\n", passes, failures);
    return failures ? 1 : 0;
}
