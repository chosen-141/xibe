// plugin_form.cpp — the plugin editor's row model. See header for the
// kind-first add contract. Pure projection: inputs → rows, no IO.

#include "xibe/runtime/panel/plugin_form.hpp"

namespace xibe::plugin_form {

namespace {

// One place for the kind vocabulary: ids, labels, and the one-line help the
// choice dropdown shows. Order = dropdown order (stdio first — the common
// case; passthrough last — the expert case).
struct KindInfo {
    const char* id;
    const char* label;
    const char* hint;
};
constexpr KindInfo kKinds[] = {
    {kKindStdio,       "Local command (stdio)",
     "launch a local MCP server process, e.g. npx or uvx"},
    {kKindHttp,        "Remote server (HTTP)",
     "connect to a Streamable-HTTP MCP server by URL"},
    {kKindSse,         "Remote server (SSE, legacy)",
     "connect to an older SSE MCP server by URL"},
    {kKindPassthrough, "Proxy tools (passthrough)",
     "run tools a proxy or gateway advertises by POSTing to a URL"},
};

[[nodiscard]] const KindInfo& kind_info(const std::string& id) {
    for (const auto& k : kKinds)
        if (id == k.id) return k;
    return kKinds[0];
}

} // namespace

form::Form build_form(const PluginFormInputs& in) {
    const bool add = in.add_mode;
    form::Builder b{add ? " Add plugin " : (" " + in.name + " ")};

    // ── Subtitle: the pane's one-line situation report ─────────────
    //
    // A connect failure is NOT a situation report — it is a message whose
    // tail says what to fix, so it goes on `error` (which wraps) and the
    // subtitle keeps describing the pane. Putting it here truncated it.
    if (!in.error.empty()) b.error(in.error);
    if (add) {
        b.subtitle("pick a kind — the fields below follow");
    } else if (in.untrusted) {
        b.subtitle("untrusted project config — approve below to enable");
    } else if (!in.enabled) {
        b.subtitle("disabled — nothing from this server is on the wire");
    } else if (in.kind == kKindPassthrough) {
        b.subtitle("forwards proxy-advertised tool calls to your URL");
    } else if (!in.error.empty()) {
        b.subtitle("not connected");
    } else {
        b.subtitle(in.connected ? "connected" : "connecting…");
    }

    // ── Kind ───────────────────────────────────────────────────────
    {
        std::vector<std::string> labels, ids, hints;
        for (const auto& k : kKinds) {
            labels.emplace_back(k.label);
            ids.emplace_back(k.id);
            hints.emplace_back(k.hint);
        }
        b.choice(kKind, "Kind", std::move(labels), std::move(ids),
                 kind_info(in.kind).id, "how xibe reaches this server",
                 std::move(hints));
        if (!add)
            b.lock("the transport is fixed — remove and re-add to change it");
    }

    // ── Identity ───────────────────────────────────────────────────
    if (add) {
        b.text(kName, "Name", in.name,
               "letters, digits, _ - : — e.g. github (its key in mcp.json)");
    }

    // ── Kind-specific transport rows ───────────────────────────────
    if (in.kind == kKindStdio) {
        b.text(kCommand, "Command", in.command,
               "program to run, found on PATH — e.g. npx");
        b.text(kArgs, "Arguments", in.args,
               "separated by spaces, no shell quoting — e.g. -y @scope/server");
    } else if (in.kind == kKindPassthrough) {
        b.text(kUrl, "URL", in.url,
               "each call POSTs its arguments as JSON here — e.g. "
               "https://gateway.local/tools");
        if (add) {
            b.text(kTools, "Tools", in.tools,
                   "tool names the proxy advertises, separated by commas");
        }
    } else {   // http / sse
        b.text(kUrl, "URL", in.url,
               "the server's MCP endpoint — e.g. https://example.com/mcp");
    }

    // ── Scope + provenance ─────────────────────────────────────────
    if (add) {
        b.choice(kScopeProject, "Save to",
                 {"User config", "This project"},
                 {kScopeUser, kScopeProjectId},
                 in.project ? kScopeProjectId : kScopeUser,
                 "which mcp.json gets the new entry",
                 {"your own mcp.json — available in every project",
                  "./.xibe/mcp.json — shared with this project only"});
    } else {
        b.header("Where it lives");
        b.text("scope_ro", "Scope", in.scope_label,
               "which config this entry was loaded from");
        b.lock("set when the server was added");
        b.text("file_ro", "Config file", in.config_file,
               "Save changes writes back to this file");
        b.lock("the mcp.json this entry is read from");
    }

    // ── Detail-mode: enabled + tools ───────────────────────────────
    if (!add) {
        b.toggle(kEnabled, "Enabled", in.enabled,
                 in.kind == kKindPassthrough
                     ? "off = its declared tools stop dispatching"
                     : "off = disconnect; nothing from it is advertised");

        if (!in.tool_rows.empty()) {
            b.header(in.kind == kKindPassthrough ? "Declared tools"
                                                 : "Advertised tools");
            for (const auto& t : in.tool_rows) {
                b.toggle(kToolPrefix + t.name, t.name, t.enabled,
                         t.description);
            }
        }
    }

    // ── Actions ────────────────────────────────────────────────────
    b.spacer();
    if (!add && in.untrusted) {
        b.action(kApprove, "Approve this server",
                 "records a hash of this exact spec; edits re-ask");
    }
    b.action(kSave, add ? "Add plugin" : "Save changes",
             add ? "validates, writes mcp.json, connects on next reload"
                 : "writes this entry back to its mcp.json");
    if (!add) {
        b.action(kRemove, "Remove…",
                 "deletes the entry from its mcp.json (asks once)");
    }

    // No b.note(): the shared key grammar comes from form_config (SSOT).
    return b.build();
}

} // namespace xibe::plugin_form
