#pragma once
// nested_instructions — the AGENTS.md / CLAUDE.md of a subfolder, handed to
// the model the first time it reads a file there.
//
// The system prompt carries the workspace root's AGENTS.md and the nearest
// one above the cwd, and nothing deeper. In a monorepo the rules that matter
// for packages/api/ live in packages/api/AGENTS.md, which the model never
// saw unless it thought to read it. OpenCode attaches those files to the
// read result; this is the same thing: on a `read` of a file, every
// instruction file in the folders between the workspace root (exclusive)
// and the file's folder that isn't already in the prompt is appended once
// per conversation, outermost first so the nearest has the last word.

#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace xibe::tools::util::nested_instructions {

inline constexpr const char* kNames[] = {"AGENTS.md", "CLAUDE.md"};
inline constexpr std::size_t kMaxBytes = 16 * 1024;   // per file
inline constexpr std::size_t kMaxFiles = 3;            // per read

struct Found {
    std::filesystem::path file;
    std::string           text;
};

// Instruction files for `target`, outermost first. Folders that hold `cwd`
// are skipped (the prompt already has the nearest of those), as are files
// whose path is in `seen`; returned files are added to `seen`. `allowed`
// can veto a file (masked paths).
[[nodiscard]] std::vector<Found> collect(
    const std::filesystem::path& target, const std::filesystem::path& root,
    const std::filesystem::path& cwd, std::unordered_set<std::string>& seen,
    const std::function<bool(const std::filesystem::path&)>& allowed = {});

// The note appended to a read result; "" for none.
[[nodiscard]] std::string format(const std::vector<Found>& found,
                                 const std::filesystem::path& root);

// collect + format with a per-conversation `seen`, kept for the process.
[[nodiscard]] std::string for_read(
    std::string_view reader, const std::filesystem::path& target,
    const std::filesystem::path& root, const std::filesystem::path& cwd,
    const std::function<bool(const std::filesystem::path&)>& allowed = {});

}  // namespace xibe::tools::util::nested_instructions
