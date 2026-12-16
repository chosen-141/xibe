#pragma once
// A subagent's report as the user reads it.
//
// The runner's text opens with a block written for the parent model
// ("Subagent report (explorer, 6 turns):", tools, outcome, session_id,
// model, how to finish it), then a blank line, then the report: markdown
// the agent wrote to be read. Every surface that shows a report (the task
// card, the background report in the thread, the agents panel, Ctrl+O)
// draws only the second part, as markdown.

#include <string>
#include <string_view>
#include <utility>

namespace xibe::ui {

// The report past the runner's header block (the whole text when there is
// none), without the runner's banner lines ("[subagent hit its turn
// budget …]", the header already says why) or the label over a partial
// report's salvaged text. When `drop_steps`, a partial report's trailing
// "Last steps:" log goes too: the findings above it are what to show first.
[[nodiscard]] std::string agent_report_markdown(std::string_view raw, bool drop_steps = false);

// The head of a report that draws in about `rows` rows (estimated: long
// lines wrap, tables and headings carry rules), cut at a paragraph break
// when one is near so a list, table or code fence is not split (an open
// fence is closed); and how many non-blank source lines were left out.
[[nodiscard]] std::pair<std::string, int> report_window(std::string_view md, int rows);

// "⋯ 40 more lines · ^O to read": the row under a cut report.
[[nodiscard]] std::string report_more_row(int more, std::string_view where);

}  // namespace xibe::ui
