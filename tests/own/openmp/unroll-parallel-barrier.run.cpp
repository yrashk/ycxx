// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: unroll-barrier-team unroll-barrier-ordered-iterations unroll-barrier-publication

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int order[10]{};
    int published[10]{};
    int received[10]{};
    int counts[2]{};
    int team_sizes[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int workers = omp_get_num_threads();
        int count = 0;
#pragma omp unroll partial(2)
        for (int index = 2; index < 7; ++index) {
            if (rank >= 0 && rank < 2 && count < 5) {
                order[5 * rank + count] = index;
                published[5 * rank + count] = 10 * index + rank;
            }
#pragma omp barrier
            if (rank >= 0 && rank < 2 && count < 5) {
                int peer = workers == 2 ? 1 - rank : rank;
                received[5 * rank + count] = published[5 * peer + count];
            }
            ++count;
        }
        if (rank >= 0 && rank < 2) {
            counts[rank] = count;
            team_sizes[rank] = workers;
        }
    }

    bool correct_team = true;
    bool correct_order = true;
    bool correct_publication = true;
    for (int rank = 0; rank < team; ++rank) {
        int peer = team == 2 ? 1 - rank : rank;
        correct_team = correct_team && team_sizes[rank] == team;
        correct_order = correct_order && counts[rank] == 5;
        for (int iteration = 0; iteration < 5; ++iteration) {
            int slot = 5 * rank + iteration;
            int index = 2 + iteration;
            correct_order = correct_order && order[slot] == index;
            correct_publication = correct_publication && received[slot] == 10 * index + peer;
        }
    }
    checks.check("unroll-barrier-team", correct_team);
    checks.check("unroll-barrier-ordered-iterations", correct_order);
    checks.check("unroll-barrier-publication", correct_publication);
    checks.report();
    return checks.passed() ? 0 : 1;
}
