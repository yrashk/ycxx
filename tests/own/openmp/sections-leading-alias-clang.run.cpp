// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: sections-leading-using-alias sections-leading-typedef-alias

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int using_result = 0;
    int typedef_result = 0;
#pragma omp parallel
    {
#pragma omp sections
        {
            using Leading = int;
#pragma omp section
            using_result = Leading(12);
        }
    }

#pragma omp parallel sections
    {
        typedef int Leading;
#pragma omp section
        typedef_result = Leading(19);
    }

    checks.check("sections-leading-using-alias", using_result == 12);
    checks.check("sections-leading-typedef-alias", typedef_result == 19);
    checks.report();
    return checks.passed() ? 0 : 1;
}
