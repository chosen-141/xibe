// run_claims_test — does a final answer present a run that never happened?
//
// Issue #165: "output from a temporary script: ['J', 'L', 'K']" with no
// script run. The detector feeds a once-per-run finish gate, so what is
// pinned is precision: real claims are caught, and hypotheticals, plans,
// expected output and code comments are not.

#include <string>

#include "agtest.hpp"

#include "xibe/domain/run_claims.hpp"

using xibe::run_claims::claimed_run;

TEST_CASE("run claims: the #165 reply and other stated runs are caught") {
    CHECK_FALSE(claimed_run(
        "I checked the tie-break. Output from a temporary script:\n\n"
        "```\n['J', 'L', 'K']\n```\n\nThis matches arrival order.").empty());
    CHECK_FALSE(claimed_run("I ran the function on your example and it returned J, L, K.").empty());
    CHECK_FALSE(claimed_run("I've run the suite again; everything is green.").empty());
    CHECK_FALSE(claimed_run("Running it prints `['J', 'L', 'K']`.").empty());
    CHECK_FALSE(claimed_run("Fixed the off-by-one in windowed(). All tests pass.").empty());
    CHECK_FALSE(claimed_run("**Output:**\n```\n42\n```").empty());
    CHECK_FALSE(claimed_run("The temporary script printed 3 rows.").empty());
    CHECK_FALSE(claimed_run("I\xe2\x80\x99ve run it twice.").empty());   // curly apostrophe
}

TEST_CASE("run claims: hypotheticals, plans and traces are not claims") {
    CHECK(claimed_run("If I ran this with step=3 it would drop the last window.").empty());
    CHECK(claimed_run("Once the tests pass, merge it.").empty());
    CHECK(claimed_run("The tests should pass now; run `make test` to confirm.").empty());
    CHECK(claimed_run("Make sure all tests pass before you push.").empty());
    CHECK(claimed_run("I ran out of turns before finishing.").empty());
    CHECK(claimed_run("Tracing it by hand: L (900) sorts before J (915), so the order is L, J, K.").empty());
    CHECK(claimed_run("Expected output:\n```\n['L', 'J', 'K']\n```").empty());
    CHECK(claimed_run("```python\n# I ran this on 3.12\nprint(sorted(xs))\n```").empty());
    CHECK(claimed_run("You can verify by running the script.").empty());
    CHECK(claimed_run("").empty());
}

// ── #159: "complete and playable" after "node: not found" ──

using xibe::run_claims::missing_program;
using xibe::run_claims::never_found;
using xibe::run_claims::Ran;
using xibe::run_claims::works_claim;

TEST_CASE("run claims: the program a command could not find") {
    CHECK(missing_program("sh: 1: node: not found\n[exit code 127]") == "node");
    CHECK(missing_program("bash: line 1: node: command not found") == "node");
    CHECK(missing_program("bash: node: command not found") == "node");
    CHECK(missing_program("zsh: command not found: node") == "node");
    CHECK(missing_program("/bin/sh: python3: not found") == "python3");
    CHECK(missing_program("'node' is not recognized as an internal or external command,") == "node");
    CHECK(missing_program("/usr/bin/env: 'node': No such file or directory") == "node");
    CHECK(missing_program("/usr/bin/env: \xe2\x80\x98node\xe2\x80\x99: No such file or directory") == "node");
    // Not a missing program.
    CHECK(missing_program("Error: not found").empty());
    CHECK(missing_program("grep: foo.txt: No such file or directory").empty());
    CHECK(missing_program("fatal: path 'x' not found").empty());
    CHECK(missing_program("ok\n").empty());
}

TEST_CASE("run claims: a missing program counts until something runs it") {
    const Ran issue[] = {
        {"node --check js/game.js", "sh: 1: node: not found\n[exit code 127]"},
        {"ls js", "bots.js\ngame.js\n"},
        {"grep -c '{' js/*.js", "js/bots.js:12\n"},
    };
    CHECK(never_found(issue, 3) == "node");

    const Ran installed[] = {
        {"node --check a.js", "sh: 1: node: not found\n[exit code 127]"},
        {"apt-get install -y nodejs", "done"},
        {"node a.js", "bots fired 14 shots\n"},
    };
    CHECK(never_found(installed, 3).empty());

    // Running it again and failing doesn't count; neither does a name inside
    // another word.
    const Ran still[] = {
        {"node a.js", "sh: 1: node: not found\n[exit code 127]"},
        {"npx node-check a.js", "[exit code 1]"},
        {"cat nodes.txt", "x"},
    };
    CHECK(never_found(still, 3) == "node");

    const Ran fine[] = {{"python3 -m pytest", "3 passed"}};
    CHECK(never_found(fine, 1).empty());
    CHECK(never_found(nullptr, 0).empty());
}

TEST_CASE("run claims: an answer that calls the work working") {
    CHECK_FALSE(works_claim(
        "Everything checks out \xe2\x80\x94 all files present, balanced, correctly linked, "
        "and all DOM hooks resolve. The game is complete and playable.").empty());
    CHECK_FALSE(works_claim("Done. The CLI is fully functional.").empty());
    CHECK_FALSE(works_claim("Fixed the parser; it works correctly now.").empty());
    CHECK_FALSE(works_claim("Everything works.").empty());
}

TEST_CASE("run claims: hedged or hypothetical 'works' is not a claim") {
    CHECK(works_claim("Node isn't available, so I couldn't run it; the game should be "
                      "playable once you open index.html.").empty());
    CHECK(works_claim("Checked by reading the code only; it is untested.").empty());
    CHECK(works_claim("The game should be playable in any browser.").empty());
    CHECK(works_claim("Open index.html to check whether it works.").empty());
    CHECK(works_claim("Make sure it works on Safari before shipping.").empty());
    CHECK(works_claim("The bots were not working: they compared Date.now() to "
                      "performance.now(). Fixed.").empty());
    CHECK(works_claim("```js\n// it works\n```").empty());
    CHECK(works_claim("The level is unplayable without the fix above.").empty());
    CHECK(works_claim("").empty());
}
