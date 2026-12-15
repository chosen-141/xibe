// request_size_budget_test — the default request stays lean.
//
// Builds the request a capable Anthropic model gets by default (tool profile
// Auto, no plugins) through prompt_cli::build, the same steps the turn builder
// runs and `xibe prompt` prints, and holds its size under a ceiling:
//
//   eager tool schemas            <= 14,000 bytes
//   system prompt                 <=  7,000 bytes
//   system prompt + eager tools   <= 20,000 bytes
//
// Deferred tools ride with defer_loading and cost no prompt tokens, so they
// are not counted. On failure the per-tool and per-section breakdown is
// printed: trim the heaviest, or move a tool out of plan::kCore.
// Inputs are xibe's own text only (no AGENTS.md, memory, skills, cwd), so the
// numbers hold on any host.

#include "agtest.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "xibe/domain/prefill_config.hpp"
#include "xibe/prefill/compose.hpp"
#include "xibe/prefill/gather.hpp"
#include "xibe/provider/selection.hpp"
#include "xibe/runtime/prompt_cli.hpp"
#include "xibe/tool/registry.hpp"
#include "xibe/tool/tool_loading.hpp"
#include "xibe/tool/tool_plan.hpp"

namespace pc = xibe::prompt_cli;
namespace pf = xibe::prefill;
namespace tl = xibe::tools::tool_loading;
namespace tp = xibe::tools::plan;

namespace {

constexpr std::size_t kEagerToolBytes = 14'000;
constexpr std::size_t kSystemBytes = 7'000;
constexpr std::size_t kRequestBytes = 20'000;

pf::Inputs bare() {
    pf::Inputs in = pf::gather(::xibe::IoAccess::grant(), pf::kAllSections);
    in.cwd = {};
    in.sandbox = std::nullopt;
    in.agents_md = {};
    in.claude_user = in.claude_project = in.claude_local = {};
    in.learned_user = in.learned_project = {};
    in.skills = {};
    return in;
}

void breakdown(const pc::Report& r) {
    std::printf("request size (%s / %s, profile %s):\n", r.provider.c_str(), r.model.c_str(),
                r.profile.c_str());
    std::printf("  system prompt %zu bytes\n", r.system_bytes);
    for (const auto& s : r.sections) std::printf("    %-22s %7lld\n", s.name.c_str(), s.bytes);
    std::vector<const pc::ToolRow*> eager;
    for (const auto& t : r.tools)
        if (!t.deferred) eager.push_back(&t);
    std::ranges::sort(eager, [](const pc::ToolRow* a, const pc::ToolRow* b) { return a->bytes > b->bytes; });
    std::printf("  eager tools %zu bytes (%zu tools; %zu deferred, %zu bytes)\n",
                r.eager_tool_bytes, eager.size(), r.tools.size() - eager.size(),
                r.deferred_tool_bytes);
    for (const auto* t : eager) std::printf("    %-24s %7zu\n", t->name.c_str(), t->bytes);
    std::printf("  total %zu bytes\n", r.prompt_bytes());
}

} // namespace

TEST_CASE("request size: the default request for a capable model stays under budget") {
    ::unsetenv("XIBE_TOOL_PROFILE");
    ::unsetenv("XIBE_TOOL_EAGER");
    tl::install_profile(tp::Profile::Auto);
    tl::install_eager({});
    tl::install(tp::Loading::Auto);

    pc::BuildInputs in;
    in.selection.kind = xibe::provider::Kind::Anthropic;
    in.model = "claude-opus-4-5";
    in.context_window = 200'000;
    in.prefill = pf::default_config();
    in.catalog = &xibe::tools::native_registry();
    in.gathered = bare();
    const auto r = pc::build(::xibe::IoAccess::grant(), in);

    CHECK(r.profile == "core");
    // Every kCore native that exists rides eager; nothing else native does.
    for (const auto& t : r.tools)
        if (t.group == "native") CHECK_MESSAGE(t.deferred == !tp::is_core(t.name), t.name);

    const bool ok = r.eager_tool_bytes <= kEagerToolBytes && r.system_bytes <= kSystemBytes
                 && r.prompt_bytes() <= kRequestBytes;
    if (!ok) breakdown(r);
    const std::string tools_msg = "eager tool schemas " + std::to_string(r.eager_tool_bytes)
                                + " > " + std::to_string(kEagerToolBytes) + " bytes";
    const std::string system_msg = "system prompt " + std::to_string(r.system_bytes)
                                 + " > " + std::to_string(kSystemBytes) + " bytes";
    const std::string total_msg = "system prompt + eager tools " + std::to_string(r.prompt_bytes())
                                + " > " + std::to_string(kRequestBytes) + " bytes";
    CHECK_MESSAGE(r.eager_tool_bytes <= kEagerToolBytes, tools_msg);
    CHECK_MESSAGE(r.system_bytes <= kSystemBytes, system_msg);
    CHECK_MESSAGE(r.prompt_bytes() <= kRequestBytes, total_msg);
}

TEST_CASE("request size: the section rows add up to the system prompt") {
    pc::BuildInputs in;
    in.selection.kind = xibe::provider::Kind::Anthropic;
    in.model = "claude-opus-4-5";
    in.context_window = 200'000;
    in.catalog = &xibe::tools::native_registry();
    in.gathered = bare();
    const auto r = pc::build(::xibe::IoAccess::grant(), in);
    long long sum = 0;
    for (const auto& s : r.sections) sum += s.bytes;
    CHECK(sum == static_cast<long long>(r.system_bytes));
    CHECK(r.system_bytes > 0);
}
