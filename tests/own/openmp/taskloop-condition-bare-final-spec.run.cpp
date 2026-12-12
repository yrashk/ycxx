// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: taskloop-bare-final-state

#include "../coverage-checks.h"
#include "taskloop-condition-bare-final.h"

int main() {
    ycxx_test::Checks<1> checks;
    checks.check("taskloop-bare-final-state", bare_final_state() == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
