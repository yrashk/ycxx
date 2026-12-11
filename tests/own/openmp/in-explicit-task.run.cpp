// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: explicit-task-initial explicit-task-outside-team explicit-task-implicit explicit-task-deferred explicit-task-undeferred explicit-task-loop explicit-task-restore

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    const int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    const int initial = omp_in_explicit_task();
    int outside = 0;
#pragma omp task shared(outside)
    {
        outside = omp_in_explicit_task();
    }
#pragma omp taskwait

    int implicit[2] = {-1, -1};
    int deferred = 0;
    int undeferred = 0;
    int restored_explicit = 0;
    int restored_implicit = -1;
    int iterations[5]{};
#pragma omp parallel
    {
        implicit[omp_get_thread_num()] = omp_in_explicit_task();
#pragma omp single
        {
#pragma omp task shared(deferred, undeferred, restored_explicit)
            {
                deferred = omp_in_explicit_task();
#pragma omp task if(0) shared(undeferred)
                {
                    undeferred = omp_in_explicit_task();
                }
                restored_explicit = omp_in_explicit_task();
            }
#pragma omp taskloop num_tasks(3) shared(iterations)
            for (int i = 0; i < 5; ++i) {
                iterations[i] = omp_in_explicit_task();
            }
#pragma omp taskwait
            restored_implicit = omp_in_explicit_task();
        }
    }

    bool all_chunks = true;
    for (int i = 0; i < 5; ++i) all_chunks = all_chunks && iterations[i] != 0;
    checks.check("explicit-task-initial", initial == 0 && omp_in_explicit_task() == 0);
    checks.check("explicit-task-outside-team", outside != 0);
    checks.check("explicit-task-implicit", implicit[0] == 0 && implicit[team - 1] == 0);
    checks.check("explicit-task-deferred", deferred != 0);
    checks.check("explicit-task-undeferred", undeferred != 0);
    checks.check("explicit-task-loop", all_chunks);
    checks.check("explicit-task-restore", restored_implicit == 0 && restored_explicit != 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
