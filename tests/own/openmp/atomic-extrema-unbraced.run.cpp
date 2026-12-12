// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: unbraced-compare-min unbraced-compare-max

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int candidates[4]{-12, 16, -98, 3};
    int smallest = -7;
    int greatest = -17;
#pragma omp parallel
    {
        int workers = omp_get_num_threads();
        for (int i = omp_get_thread_num(); i < 4; i += workers) {
            int candidate = candidates[i];
#pragma omp atomic compare
            if (candidate < smallest) smallest = candidate;
#pragma omp atomic seq_cst compare
            if (greatest < candidate) greatest = candidate;
        }
    }
    checks.check("unbraced-compare-min", smallest == -98);
    checks.check("unbraced-compare-max", greatest == 16);
    checks.report();
    return checks.passed() ? 0 : 1;
}
