// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: taskloop-near-int-min taskloop-near-int-max

#include <climits>
#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int low[3]{};
    int high[3]{};
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop num_tasks(2) shared(low)
        for (int index = INT_MIN; index < INT_MIN + 3; ++index)
            ++low[index - INT_MIN];

#pragma omp taskloop num_tasks(2) shared(high)
        for (int index = INT_MAX - 3; index < INT_MAX; ++index)
            ++high[index - (INT_MAX - 3)];
    }
    checks.check("taskloop-near-int-min", low[0] == 1 && low[1] == 1 && low[2] == 1);
    checks.check("taskloop-near-int-max", high[0] == 1 && high[1] == 1 && high[2] == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
