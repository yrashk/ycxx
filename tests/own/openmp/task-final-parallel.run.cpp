// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-final-nested-team task-final-active-implicit-nonfinal task-final-restored-after-parallel

#include <omp.h>
#include "../coverage-checks.h"

void inspect_nested_team(int* states, int* workers, int* levels) noexcept {
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2) {
            states[rank] = omp_in_final() != 0;
            workers[rank] = omp_get_num_threads();
            levels[rank] = omp_get_level();
        }
    }
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(2);
    int expected_team = omp_get_thread_limit() >= 2 ? 2 : 1;

    int states[2]{-1, -1};
    int workers[2]{};
    int levels[2]{};
    bool final_before = false;
    bool final_after = false;
#pragma omp parallel num_threads(1)
#pragma omp single
    {
#pragma omp task final(1) shared(states, workers, levels, final_before, final_after)
        {
            omp_set_num_threads(expected_team);
            final_before = omp_in_final() != 0;
            inspect_nested_team(states, workers, levels);
            final_after = omp_in_final() != 0;
        }
    }

    int last_worker = expected_team - 1;
    checks.check("task-final-nested-team", workers[0] == expected_team && workers[last_worker] == expected_team &&
                 levels[0] == 2 && levels[last_worker] == 2);
    // The reference runtimes agree on new active teams and disagree for serialized regions.
    bool active_implicit_nonfinal = expected_team == 1 || (states[0] == 0 && states[last_worker] == 0);
    checks.check("task-final-active-implicit-nonfinal", active_implicit_nonfinal);
    checks.check("task-final-restored-after-parallel", final_before && final_after && omp_in_final() == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
