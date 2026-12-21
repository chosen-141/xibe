// nested_instructions_test — reading a file under a folder with its own
// AGENTS.md hands the model that folder's rules once.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>

#include "agtest.hpp"

#include "xibe/tool/util/nested_instructions.hpp"

namespace fs = std::filesystem;
namespace ni = xibe::tools::util::nested_instructions;

namespace {

void put(const fs::path& p, const std::string& body) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << body;
}

struct Tree {
    fs::path root;
    Tree() {
        root = fs::temp_directory_path()
             / ("xibe-ni-" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
        fs::remove_all(root);
        put(root / "AGENTS.md", "root rules");
        put(root / "packages/api/AGENTS.md", "api rules");
        put(root / "packages/api/src/CLAUDE.md", "src notes");
        put(root / "packages/api/src/main.cpp", "int main(){}");
        put(root / "packages/web/index.ts", "x");
    }
    ~Tree() { std::error_code ec; fs::remove_all(root, ec); }
};

}  // namespace

TEST_CASE("nested instructions: the folders between root and file, outermost first, once") {
    Tree t;
    std::unordered_set<std::string> seen;
    auto found = ni::collect(t.root / "packages/api/src/main.cpp", t.root, t.root, seen);
    REQUIRE(found.size() == 2);
    CHECK(found[0].text == "api rules");
    CHECK(found[1].text == "src notes");
    // The root's file is in the prompt already.
    for (const auto& f : found) CHECK(f.text != "root rules");

    const auto note = ni::format(found, t.root);
    CHECK(note.find("packages/api/AGENTS.md") != std::string::npos);
    CHECK(note.find("<system-reminder>") != std::string::npos);

    // Second read in the same conversation: nothing new.
    CHECK(ni::collect(t.root / "packages/api/src/main.cpp", t.root, t.root, seen).empty());
    // A folder without its own file: nothing.
    CHECK(ni::collect(t.root / "packages/web/index.ts", t.root, t.root, seen).empty());
    // Relative paths resolve against the root.
    std::unordered_set<std::string> fresh;
    CHECK(ni::collect("packages/api/src/main.cpp", t.root, t.root, fresh).size() == 2);
}

TEST_CASE("nested instructions: skips what the cwd's prompt has, outside paths and vetoed files") {
    Tree t;
    std::unordered_set<std::string> seen;
    // Working inside packages/api: its AGENTS.md is the prompt's package block.
    auto found = ni::collect(t.root / "packages/api/src/main.cpp", t.root,
                             t.root / "packages/api", seen);
    REQUIRE(found.size() == 1);
    CHECK(found[0].text == "src notes");

    std::unordered_set<std::string> s2;
    CHECK(ni::collect(t.root.parent_path() / "elsewhere/x.cpp", t.root, t.root, s2).empty());

    std::unordered_set<std::string> s3;
    auto none = ni::collect(t.root / "packages/api/src/main.cpp", t.root, t.root, s3,
                            [](const fs::path&) { return false; });
    CHECK(none.empty());
}

TEST_CASE("nested instructions: for_read remembers per conversation") {
    Tree t;
    const auto file = t.root / "packages/api/src/main.cpp";
    CHECK(!ni::for_read("conv-a", file, t.root, t.root).empty());
    CHECK(ni::for_read("conv-a", file, t.root, t.root).empty());
    CHECK(!ni::for_read("conv-b", file, t.root, t.root).empty());
}
