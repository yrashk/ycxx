// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: collapse-spec-outer-empty-index collapse-spec-inner-empty-indices collapse-spec-both-empty-index collapse-spec-empty-no-body-visits

#include "loop-collapse-empty.h"

int main() {
    ycxx_test::Checks<4> checks;
    configure_team();
    // The inner initializer is never reached when the outer loop has zero trips.
    EmptyLoopResult outer_empty = inspect_empty_loop(3, 11, false);
    EmptyLoopResult inner_empty = inspect_empty_loop(7, 8, true);
    EmptyLoopResult both_empty = inspect_empty_loop(3, 8, false);

    checks.check("collapse-spec-outer-empty-index", outer_empty.outer_index == 3);
    checks.check("collapse-spec-inner-empty-indices", inner_empty.outer_index == 7 && inner_empty.inner_index == 8);
    checks.check("collapse-spec-both-empty-index", both_empty.outer_index == 3);
    checks.check("collapse-spec-empty-no-body-visits",
                 outer_empty.visits == 0 && inner_empty.visits == 0 && both_empty.visits == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
