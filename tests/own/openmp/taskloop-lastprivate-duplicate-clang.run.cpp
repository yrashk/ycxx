// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: taskloop-lastprivate-repeated

#include "../coverage-checks.h"
#include "taskloop-lastprivate-duplicate.h"

int main() {
    ycxx_test::Checks<1> checks;
    checks.check("taskloop-lastprivate-repeated", repeated_taskloop_result() == 34);
    checks.report();
    return checks.passed() ? 0 : 1;
}
