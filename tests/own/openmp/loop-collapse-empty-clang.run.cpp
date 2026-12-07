// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: collapse-clang-outer-empty-indices collapse-clang-inner-empty-indices collapse-clang-both-empty-indices collapse-clang-empty-no-body-visits

#include "loop-collapse-empty.h"

int main() {
    ycxx_test::Checks<4> checks;
    configure_team();
    EmptyLoopResult outer_empty = inspect_empty_loop(3, 11, true);
    EmptyLoopResult inner_empty = inspect_empty_loop(7, 8, true);
    EmptyLoopResult both_empty = inspect_empty_loop(3, 8, true);

    checks.check("collapse-clang-outer-empty-indices", outer_empty.outer_index == -81 && outer_empty.inner_index == -92);
    checks.check("collapse-clang-inner-empty-indices", inner_empty.outer_index == -81 && inner_empty.inner_index == -92);
    checks.check("collapse-clang-both-empty-indices", both_empty.outer_index == -81 && both_empty.inner_index == -92);
    checks.check("collapse-clang-empty-no-body-visits",
                 outer_empty.visits == 0 && inner_empty.visits == 0 && both_empty.visits == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
