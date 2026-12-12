// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: loop-concurrent-atomic-update

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int total = 7;
#pragma omp parallel
    {
#pragma omp loop order(concurrent)
        for (int index = 0; index < 5; ++index) {
#pragma omp atomic update
            total += index + 2;
        }
    }

    checks.check("loop-concurrent-atomic-update", total == 27);
    checks.report();
    return checks.passed() ? 0 : 1;
}
