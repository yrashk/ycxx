// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: nested-parallel-firstprivate nested-parallel-shared-captures nested-parallel-active-levels nested-parallel-serialization nested-parallel-adjacent

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(2);
    int limit = omp_get_thread_limit();
    int outer_size = limit >= 2 ? 2 : 1;
    int seed = 7;
    int values[4]{};
    int active[4]{};
    int counted[2]{};
    int serialized[2]{};
#pragma omp parallel num_threads(2)
    {
        int outer = omp_get_thread_num();
        int base = outer * 2;
        int outer_active = omp_get_active_level();
#pragma omp parallel num_threads(2) firstprivate(seed) shared(base, outer_active)
        {
            int inner = omp_get_thread_num();
            int i = base + inner;
            ++seed;
            values[i] = seed + i;
            active[i] = omp_get_level() == 2 && omp_get_active_level() == outer_active + (omp_get_num_threads() > 1);
            if (inner == 0) counted[outer] = omp_get_num_threads();
        }
        omp_set_max_active_levels(1);
#pragma omp parallel num_threads(2)
        {
            if (omp_get_thread_num() == 0)
                serialized[outer] = omp_get_level() == 2 && omp_get_num_threads() == 1 && omp_get_active_level() == outer_active;
        }
    }
    bool firstprivate_ok = seed == 7;
    bool shared_ok = true;
    bool active_ok = true;
    bool serialized_ok = true;
    for (int outer = 0; outer < outer_size; ++outer) {
        int count = counted[outer];
        shared_ok = shared_ok && count >= 1 && count <= 2;
        if (limit >= 4) shared_ok = shared_ok && count == 2;
        if (limit <= 2) shared_ok = shared_ok && count == 1;
        for (int inner = 0; inner < count; ++inner) {
            int i = outer * 2 + inner;
            firstprivate_ok = firstprivate_ok && values[i] - i == 8;
            active_ok = active_ok && active[i] == 1;
        }
        serialized_ok = serialized_ok && serialized[outer] == 1;
    }
    int adjacent = 0;
#pragma omp parallel num_threads(1)
#pragma omp parallel num_threads(1)
    { adjacent = omp_get_level(); }
    checks.check("nested-parallel-firstprivate", firstprivate_ok);
    checks.check("nested-parallel-shared-captures", shared_ok);
    checks.check("nested-parallel-active-levels", active_ok);
    checks.check("nested-parallel-serialization", serialized_ok && omp_get_max_active_levels() == 2);
    checks.check("nested-parallel-adjacent", adjacent == 2);
    checks.report();
    return checks.passed() ? 0 : 1;
}
