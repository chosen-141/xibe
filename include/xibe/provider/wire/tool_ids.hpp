#pragma once
// Tool-call ids and names as each provider will accept them on replay.
//
// A thread outlives the provider that wrote it: switch from Kimi
// ("functions.read:0") or a salvaged call ("call_salvaged_3") to Claude or
// Mistral and the old ids go back on the wire. Anthropic accepts only
// [a-zA-Z0-9_-]; Mistral wants exactly nine letters and digits. Either one
// 400s the whole request over a call from an hour ago.
//
// Pure and deterministic: a call and its result map to the same id without
// any table, and an id the provider already accepts passes unchanged (its
// own ids, so the prompt cache is untouched in the common case). Two
// different ids never collide in practice: a rewritten id carries a hash of
// the original.

#include <cstdint>
#include <string>
#include <string_view>

namespace xibe::provider::wire {

namespace tool_ids_detail {

[[nodiscard]] constexpr std::uint64_t fnv1a(std::string_view s) noexcept {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (char c : s) h = (h ^ static_cast<unsigned char>(c)) * 0x100000001b3ull;
    return h;
}

[[nodiscard]] constexpr bool alnum(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

[[nodiscard]] constexpr bool anthropic_char(char c) noexcept {
    return alnum(c) || c == '_' || c == '-';
}

}  // namespace tool_ids_detail

// [a-zA-Z0-9_-]+, at most 64 characters.
[[nodiscard]] inline std::string anthropic_tool_id(std::string_view id) {
    using namespace tool_ids_detail;
    bool ok = !id.empty() && id.size() <= 64;
    for (char c : id) ok = ok && anthropic_char(c);
    if (ok) return std::string{id};
    std::string out;
    for (char c : id.substr(0, 40)) out.push_back(anthropic_char(c) ? c : '_');
    static constexpr char kHex[] = "0123456789abcdef";
    std::uint64_t h = fnv1a(id);
    out += "_x";
    for (int i = 0; i < 12; ++i, h >>= 4) out.push_back(kHex[h & 0xf]);
    return out;
}

// Exactly nine of [a-zA-Z0-9] (Mistral's chat API).
[[nodiscard]] inline std::string mistral_tool_id(std::string_view id) {
    using namespace tool_ids_detail;
    bool ok = id.size() == 9;
    for (char c : id) ok = ok && alnum(c);
    if (ok) return std::string{id};
    static constexpr char kB62[] =
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    std::uint64_t h = fnv1a(id);
    std::string out;
    for (int i = 0; i < 9; ++i, h /= 62) out.push_back(kB62[h % 62]);
    return out;
}

// A tool name as Anthropic and OpenAI-chat accept it: [a-zA-Z0-9_-]{1,64}.
// Real tool names already are; this only catches a name a model invented
// ("functions.read", "repo/search") that was kept in the thread.
[[nodiscard]] inline std::string safe_tool_name(std::string_view name) {
    using namespace tool_ids_detail;
    std::string out;
    for (char c : name.substr(0, 64)) out.push_back(anthropic_char(c) ? c : '_');
    if (out.empty()) out = "unknown_tool";
    return out;
}

}  // namespace xibe::provider::wire
