// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: task-bare-final-state task-bare-final-included-child task-bare-final-encounterer

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    bool root_final = false;
    int child_effect = -1;
    int observed_child = -1;
    bool encounterer_nonfinal = false;
#pragma omp parallel
#pragma omp single
    {
#pragma omp task final shared(root_final, child_effect, observed_child)
        {
            root_final = omp_in_final() != 0;
            int rank = omp_get_thread_num();
#pragma omp task shared(child_effect)
            {
                int included = omp_in_final() && omp_get_thread_num() == rank;
#pragma omp atomic write relaxed
                child_effect = included;
            }
#pragma omp atomic read relaxed
            observed_child = child_effect;
        }
        encounterer_nonfinal = omp_in_final() == 0;
    }

    checks.check("task-bare-final-state", root_final);
    checks.check("task-bare-final-included-child", observed_child == 1);
    checks.check("task-bare-final-encounterer", encounterer_nonfinal && omp_in_final() == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
