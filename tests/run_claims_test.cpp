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
