// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: worksharing-task-index-firstprivate worksharing-task-private-firstprivate worksharing-task-originals reduction-barrier-completes-task orphan-task-local-static

#include <omp.h>
#include "../coverage-checks.h"

bool record_worksharing_captures(int* indices, int* values) noexcept {
    int index = -17;
    int temporary = -29;
#pragma omp parallel
    {
#pragma omp for schedule(static, 1) private(temporary)
        for (index = 1; index < 5; ++index) {
            temporary = 20 + 3 * index;
#pragma omp task shared(indices, values)
            {
                if (index >= 1 && index < 5) {
                    indices[index] += index;
                    values[index] += temporary;
                }
            }
            temporary = -1;
        }
    }
    return index == -17 && temporary == -29;
}

bool reduction_waits_for_task() noexcept {
    int sum = 5;
    int task_effect = 0;
    int after_reduction = 0;
#pragma omp parallel num_threads(1)
    {
#pragma omp task shared(task_effect)
        {
            task_effect = 31;
        }
#pragma omp for schedule(static) reduction(+:sum)
        for (int i = 0; i < 4; ++i)
            sum += i + 1;
        after_reduction = task_effect;
    }
    return sum == 15 && after_reduction == 31;
}

int increment_local_static(int delta) noexcept {
    static int total = 41;
    int* original = &total;
    bool same_object = false;
#pragma omp task shared(original, same_object)
    {
        total += delta;
        same_object = &total == original;
    }
#pragma omp taskwait
    return same_object ? total : -1;
}

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int indices[6]{};
    int values[6]{};
    bool originals = record_worksharing_captures(indices, values);
    bool index_captures = indices[0] == 0 && indices[5] == 0;
    bool private_captures = values[0] == 0 && values[5] == 0;
    for (int id = 1; id < 5; ++id) {
        index_captures = index_captures && indices[id] == id;
        private_captures = private_captures && values[id] == 20 + 3 * id;
    }
    checks.check("worksharing-task-index-firstprivate", index_captures);
    checks.check("worksharing-task-private-firstprivate", private_captures);
    checks.check("worksharing-task-originals", originals);
    checks.check("reduction-barrier-completes-task", reduction_waits_for_task());

    int first = 0;
    int second = 0;
#pragma omp parallel
    {
        if (omp_get_thread_num() == 0) {
            first = increment_local_static(5);
            second = increment_local_static(9);
        }
    }
    checks.check("orphan-task-local-static", first == 46 && second == 55);
    checks.report();
    return checks.passed() ? 0 : 1;
}
