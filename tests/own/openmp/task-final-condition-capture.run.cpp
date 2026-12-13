// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-final-condition-only-bool task-final-condition-only-unsigned task-final-condition-only-long

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bool_state[4]{-1, -1, -1, -1};
    int unsigned_state[4]{-1, -1, -1, -1};
    int long_state[4]{-1, -1, -1, -1};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool flag = true;
        unsigned unsigned_flag = 0u;
        long long_flag = 5L;

#pragma omp taskgroup
        {
            for (int sample = 0; sample < 2; ++sample) {
                int slot = 2 * rank + sample;
#pragma omp task shared(bool_state, unsigned_state, long_state)
                {
                    // Each condition is referenced in this task only by a child clause.
#pragma omp task final(flag) shared(bool_state)
                    bool_state[slot] = omp_in_final() != 0;
#pragma omp task final(unsigned_flag) shared(unsigned_state)
                    unsigned_state[slot] = omp_in_final() != 0;
#pragma omp task final(long_flag) shared(long_state)
                    long_state[slot] = omp_in_final() != 0;
                }
                flag = !flag;
                unsigned_flag = unsigned_flag == 0u ? 7u : 0u;
                long_flag = long_flag == 0L ? 5L : 0L;
            }
        }
    }

    bool bool_ok = true;
    bool unsigned_ok = true;
    bool long_ok = true;
    for (int rank = 0; rank < team; ++rank) {
        int first = 2 * rank;
        bool_ok = bool_ok && bool_state[first] == 1 && bool_state[first + 1] == 0;
        unsigned_ok = unsigned_ok && unsigned_state[first] == 0 && unsigned_state[first + 1] == 1;
        long_ok = long_ok && long_state[first] == 1 && long_state[first + 1] == 0;
    }
    checks.check("task-final-condition-only-bool", bool_ok);
    checks.check("task-final-condition-only-unsigned", unsigned_ok);
    checks.check("task-final-condition-only-long", long_ok);
    checks.report();
    return checks.passed() ? 0 : 1;
}
