// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: firstprivate-unused-item

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    int unused;
    int observed = 0;
#pragma omp parallel num_threads(1) firstprivate(unused) shared(observed)
    {
        observed = 19;
    }
    checks.check("firstprivate-unused-item", observed == 19);
    checks.report();
    return checks.passed() ? 0 : 1;
}
