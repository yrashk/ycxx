// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-signed-visits taskloop-num-tasks-private-counter taskloop-firstprivate-snapshot taskloop-implicit-group-descendants

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int visits[9]{};
    int values[9]{};
    int children[9]{};
    int grandchildren[9]{};
    int logical_tasks = 0;
    bool originals_intact = false;
    bool descendants_complete = false;
#pragma omp parallel
#pragma omp single
    {
        int per_task_count = 0;
        int snapshot = 17;
#pragma omp taskloop num_tasks(3) firstprivate(per_task_count, snapshot) shared(visits, values, logical_tasks, children, grandchildren)
        for (int index = -4; index < 5; ++index) {
            int slot = index + 4;
            if (per_task_count == 0) {
#pragma omp atomic update relaxed
                logical_tasks += 1;
            }
            ++per_task_count;
            snapshot += 2;
#pragma omp atomic update relaxed
            visits[slot] += 1;
#pragma omp atomic write relaxed
            values[slot] = snapshot - 2 * per_task_count + index;

#pragma omp task firstprivate(slot) shared(children)
            {
#pragma omp atomic update relaxed
                children[slot] += 40 + slot;
#pragma omp task firstprivate(slot) shared(grandchildren)
                {
#pragma omp atomic update relaxed
                    grandchildren[slot] += 60 + slot;
                }
            }
        }

        originals_intact = per_task_count == 0 && snapshot == 17;
        descendants_complete = true;
        for (int slot = 0; slot < 9; ++slot) {
            int child = 0;
            int grandchild = 0;
#pragma omp atomic read relaxed
            child = children[slot];
#pragma omp atomic read relaxed
            grandchild = grandchildren[slot];
            descendants_complete = descendants_complete && child == 40 + slot && grandchild == 60 + slot;
        }
    }

    bool exactly_once = true;
    bool snapshot_values = originals_intact;
    for (int slot = 0; slot < 9; ++slot) {
        exactly_once = exactly_once && visits[slot] == 1;
        snapshot_values = snapshot_values && values[slot] == 13 + slot;
    }
    checks.check("taskloop-signed-visits", exactly_once);
    checks.check("taskloop-num-tasks-private-counter", logical_tasks == 3);
    checks.check("taskloop-firstprivate-snapshot", snapshot_values);
    checks.check("taskloop-implicit-group-descendants", descendants_complete);
    checks.report();
    return checks.passed() ? 0 : 1;
}
