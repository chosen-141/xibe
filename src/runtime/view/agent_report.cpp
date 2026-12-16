#include "xibe/runtime/view/agent_report.hpp"

#include <algorithm>
#include <vector>

#include "xibe/runtime/view/look.hpp"

namespace xibe::ui {

namespace {

[[nodiscard]] bool is_empty_line(std::string_view s) {
    return s.find_first_not_of(" \t\r") == std::string_view::npos;
}

[[nodiscard]] std::vector<std::string_view> lines_of(std::string_view s) {
    std::vector<std::string_view> out;
    for (std::size_t at = 0; at <= s.size();) {
        const auto e = s.find('\n', at);
        out.push_back(s.substr(at, e == std::string_view::npos ? e : e - at));
        if (e == std::string_view::npos) break;
        at = e + 1;
    }
    return out;
}

// About how many rows a markdown source line takes once drawn in a card
// ~76 columns wide: a long line wraps, a heading gets a rule under it, a
// table row a rule between it and the next. An estimate (the view's width
// isn't known here), close enough to keep a glance a glance.
[[nodiscard]] int drawn_rows(std::string_view ln, bool in_code) {
    constexpr int kCols = 76;
    if (in_code) return 1;
    const auto lead = ln.find_first_not_of(' ');
    if (lead == std::string_view::npos) return 1;
    const std::string_view t = ln.substr(lead);
    if (t.starts_with('#')) return 2;
    int cols = 0;
    for (const char c : ln)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++cols;
    const int wrapped = std::max(1, (cols + kCols - 1) / kCols);
    if (t.starts_with('|'))
        return t.find_first_not_of("|-: ") == std::string_view::npos ? 1 : wrapped + 1;
    return wrapped;
}

}  // namespace

std::string agent_report_markdown(std::string_view raw, bool drop_steps) {
    if (const auto h = raw.find("Subagent report (");
        h != std::string_view::npos && (h == 0 || raw[h - 1] == '\n')) {
        const auto b = raw.find("\n\n", h);
        raw = b == std::string_view::npos ? std::string_view{} : raw.substr(b + 2);
    }
    std::string out;
    bool last_blank = true;
    bool in_table = false;
    bool in_code = false;
    for (std::string_view ln : lines_of(raw)) {
        while (!ln.empty() && ln.back() == '\r') ln.remove_suffix(1);
        if (ln.starts_with("[subagent ") || ln.starts_with("Last text the subagent produced")) continue;
        if (drop_steps && ln == "Last steps:") break;
        if (is_empty_line(ln)) {
            if (!last_blank) out += '\n';
            last_blank = true;
            in_table = false;
            continue;
        }
        const auto lead = ln.find_first_not_of(' ');
        if (lead != std::string_view::npos && ln.substr(lead).starts_with("```")) in_code = !in_code;
        // Models often start a table on the line after a sentence; markdown
        // would read it as more of the sentence. Give it its own block.
        const bool row = !in_code && lead != std::string_view::npos && ln[lead] == '|';
        if (row && !in_table && !last_blank) out += '\n';
        in_table = row;
        out += ln;
        out += '\n';
        last_blank = false;
    }
    while (!out.empty() && out.back() == '\n') out.pop_back();
    return out;
}

std::pair<std::string, int> report_window(std::string_view md, int rows) {
    auto lines = lines_of(md);
    while (!lines.empty() && is_empty_line(lines.back())) lines.pop_back();
    // at[i]: rows drawn by lines [0, i).
    std::vector<int> at(lines.size() + 1, 0);
    bool in_code = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto lead = lines[i].find_first_not_of(' ');
        const bool fence = lead != std::string_view::npos && lines[i].substr(lead).starts_with("```");
        at[i + 1] = at[i] + drawn_rows(lines[i], in_code || fence);
        if (fence) in_code = !in_code;
    }
    std::size_t cut = lines.size();
    // A few rows over is not worth a "⋯ 2 more" row.
    if (at.back() > rows + 3) {
        cut = 1;
        while (cut < lines.size() && at[cut + 1] <= rows) ++cut;
        // End where a paragraph does, if one ends in the second half.
        for (std::size_t i = cut; i > 1 && at[i] * 2 > rows; --i)
            if (is_empty_line(lines[i - 1])) { cut = i - 1; break; }
        // Never end on a heading whose section is cut away.
        for (;;) {
            std::size_t last = cut;
            while (last > 0 && is_empty_line(lines[last - 1])) --last;
            if (last <= 1 || !lines[last - 1].starts_with('#')) break;
            cut = last - 1;
        }
        while (cut > 1 && is_empty_line(lines[cut - 1])) --cut;
    }
    int fences = 0;
    std::string out;
    for (std::size_t i = 0; i < cut; ++i) {
        const auto t = lines[i].substr(std::min(lines[i].size(), lines[i].find_first_not_of(' ')));
        if (t.starts_with("```")) ++fences;
        if (i) out += '\n';
        out += lines[i];
    }
    // An open code fence would swallow the rest of the card.
    if (fences % 2) out += "\n```";
    int more = 0;
    for (std::size_t i = cut; i < lines.size(); ++i)
        if (!is_empty_line(lines[i])) ++more;
    return {std::move(out), more};
}

std::string report_more_row(int more, std::string_view where) {
    return std::string{mark::more} + " " + std::to_string(more)
         + (more == 1 ? " more line" : " more lines") + mark::sep + std::string{where};
}

}  // namespace xibe::ui
