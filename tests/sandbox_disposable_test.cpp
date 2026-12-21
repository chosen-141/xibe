// sandbox_disposable_test — where `--sandbox auto` means off.
//
// A container, or `xibe run` as root (how agent benchmarks and cloud boxes
// run), is already the isolation, and per-command wrapping there costs
// tasks their /tmp, their localhost and their background servers. The
// detection itself reads the host; what is pinned here is the override a
// harness uses, and that the masks follow an explicit off.

#include <cstdlib>
#include <string>

#include <maya/core/target.hpp>
#include "agtest.hpp"

#include "xibe/tool/util/sandbox.hpp"

namespace sb = xibe::tools::util::sandbox;

#if !MAYA_OS_WINDOWS
TEST_CASE("sandbox: XIBE_HOST_DISPOSABLE overrides host detection") {
    ::setenv("XIBE_HOST_DISPOSABLE", "1", 1);
    CHECK(!sb::disposable_host().empty());
    ::setenv("XIBE_HOST_DISPOSABLE", "0", 1);
    CHECK(sb::disposable_host().empty());
    ::unsetenv("XIBE_HOST_DISPOSABLE");
}
#endif

TEST_CASE("sandbox: the unbounded-files switch round-trips") {
    CHECK(!sb::files_unbounded());
    sb::set_files_unbounded(true);
    CHECK(sb::files_unbounded());
    sb::set_files_unbounded(false);
    CHECK(!sb::files_unbounded());
}
