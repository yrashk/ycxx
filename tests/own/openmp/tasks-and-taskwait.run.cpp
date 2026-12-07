// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskwait-implicit-firstprivate-ids task-inherited-controls task-nested-taskwait task-controls-restored task-explicit-barrier task-implicit-barrier

#include <omp.h>
#include "../coverage-checks.h"

bool wait_for_child(int id) noexcept {
    int child_result = 0;
#pragma omp task shared(child_result)
    {
        if (omp_get_max_threads() == 7 + id && omp_get_max_active_levels() == 2)
            child_result = 30 + id;
        omp_set_num_threads(31);
        omp_set_max_active_levels(1);
    }
#pragma omp taskwait
    return child_result == 30 + id && omp_get_max_threads() == 7 + id &&
           omp_get_max_active_levels() == 2;
}

bool values_equal(const int* values, int first) noexcept {
    for (int i = 0; i < 4; ++i) {
        if (values[i] != first + i)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int waited[4]{};
    int inherited[4]{};
    int children[4]{};
    int explicit_results[4]{};
    int implicit_results[4]{};
    bool after_taskwait = false;
    bool inherited_settings = false;
    bool waited_for_children = false;
    bool restored_settings = false;
    bool after_explicit_barrier = false;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int workers = omp_get_num_threads();
        if (rank == 0) {
            for (int id = 0; id < 4; ++id) {
                omp_set_num_threads(3 + id);
#pragma omp task shared(waited, inherited, children)
                {
                    waited[id] = 100 + id;
                    if (omp_get_max_threads() == 3 + id && omp_get_max_active_levels() == 1)
                        inherited[id] = 20 + id;
                    omp_set_num_threads(7 + id);
                    omp_set_max_active_levels(2);
                    if (wait_for_child(id))
                        children[id] = 30 + id;
                }
            }
            omp_set_num_threads(19);
#pragma omp taskwait
            after_taskwait = values_equal(waited, 100);
            inherited_settings = values_equal(inherited, 20);
            waited_for_children = values_equal(children, 30);
            restored_settings = omp_get_max_threads() == 19 && omp_get_max_active_levels() == 1;

            for (int id = 0; id < 4; ++id) {
#pragma omp task shared(explicit_results)
                {
                    explicit_results[id] = 200 + id;
                }
            }
        }
#pragma omp barrier
        if (rank == workers - 1)
            after_explicit_barrier = values_equal(explicit_results, 200) && workers == team;

        if (rank == 0) {
            for (int id = 0; id < 4; ++id) {
#pragma omp task shared(implicit_results)
                {
                    implicit_results[id] = 300 + id;
                }
            }
        }
    }

    checks.check("taskwait-implicit-firstprivate-ids", after_taskwait);
    checks.check("task-inherited-controls", inherited_settings);
    checks.check("task-nested-taskwait", waited_for_children);
    checks.check("task-controls-restored", restored_settings && omp_get_max_threads() == team &&
                 omp_get_max_active_levels() == 1);
    checks.check("task-explicit-barrier", after_explicit_barrier);
    checks.check("task-implicit-barrier", values_equal(implicit_results, 300));
    checks.report();
    return checks.passed() ? 0 : 1;
}
