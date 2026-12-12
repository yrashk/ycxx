// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// TIMEOUT: 30
// CHECKS: collapse-gcc-inner-empty-indices collapse-gcc-empty-no-body-visits

#include "loop-collapse-empty.h"

int main() {
    ycxx_test::Checks<2> checks;
    configure_team();
    EmptyLoopResult inner_empty = inspect_empty_loop(7, 8, true);

    checks.check("collapse-gcc-inner-empty-indices", inner_empty.outer_index == -81 && inner_empty.inner_index == -92);
    checks.check("collapse-gcc-empty-no-body-visits", inner_empty.visits == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
