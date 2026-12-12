// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskyield-serial-helper taskyield-tied-continuation taskyield-tied-rank taskyield-team-state taskyield-task-local-state taskyield-final-state taskyield-child-at-group-exit

#include <omp.h>
#include "../coverage-checks.h"

bool yield_in_serial_helper(int expected_threads) noexcept {
    int progress = 9;
    int before_rank = omp_get_thread_num();
    int before_team = omp_get_num_threads();
    int before_level = omp_get_level();
    int before_limit = omp_get_max_threads();
#pragma omp taskyield
    progress += 8;
    return progress == 17 && before_rank == 0 && omp_get_thread_num() == before_rank &&
           before_team == 1 && omp_get_num_threads() == before_team &&
           before_level == 0 && omp_get_level() == before_level &&
           before_limit == expected_threads && omp_get_max_threads() == before_limit && !omp_in_final();
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    checks.check("taskyield-serial-helper", yield_in_serial_helper(team));

    int progress = 0;
    bool tied_rank = false;
    bool team_state = false;
    bool task_state = false;
    bool final_state = false;
    int child_effect = 0;
    bool child_completed = false;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskgroup
        {
#pragma omp task shared(progress, tied_rank, team_state, task_state)
            {
                omp_set_num_threads(3);
                int rank_before = omp_get_thread_num();
                int team_before = omp_get_num_threads();
                int level_before = omp_get_level();
                int active_before = omp_get_active_level();
                int threads_before = omp_get_max_threads();
                int final_before = omp_in_final();
                int local = 7;
#pragma omp task shared(child_effect)
                {
                    omp_set_num_threads(5);
                    child_effect = omp_get_max_threads();
                }
#pragma omp taskyield
                local = 2 * local + 1;
#pragma omp taskyield
                progress = local + 3;
                tied_rank = rank_before >= 0 && rank_before < team &&
                            omp_get_thread_num() == rank_before;
                team_state = team_before == team && omp_get_num_threads() == team_before &&
                             level_before == 1 && omp_get_level() == level_before &&
                             active_before == (team > 1 ? 1 : 0) && omp_get_active_level() == active_before;
                task_state = threads_before == 3 && omp_get_max_threads() == threads_before &&
                             final_before == 0 && !omp_in_final();
            }
#pragma omp task final(true) shared(final_state)
            {
                bool final_before = omp_in_final() != 0;
#pragma omp taskyield
                final_state = final_before && omp_in_final() != 0;
            }
        }
        child_completed = child_effect == 5;
    }

    checks.check("taskyield-tied-continuation", progress == 18);
    checks.check("taskyield-tied-rank", tied_rank);
    checks.check("taskyield-team-state", team_state);
    checks.check("taskyield-task-local-state", task_state);
    checks.check("taskyield-final-state", final_state && !omp_in_final());
    checks.check("taskyield-child-at-group-exit", child_completed);
    checks.report();
    return checks.passed() ? 0 : 1;
}
