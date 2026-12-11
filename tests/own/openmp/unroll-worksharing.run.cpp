// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: unroll-worksharing-visits unroll-worksharing-team unroll-worksharing-group-owners

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    int visits[54]{};
    int observed_team_sizes[3]{};
    int bound = 16;
#pragma omp parallel for schedule(static, 1)
#pragma omp unroll partial(4)
    for (int index = 2; index < bound; ++index) {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3) {
            ++visits[18 * rank + index];
            observed_team_sizes[rank] = omp_get_num_threads();
        }
    }

    bool exactly_once = true;
    bool group_owners = true;
    for (int index = 0; index < 18; ++index) {
        bool in_range = index >= 2 && index < bound;
        int recorded = 0;
        for (int rank = 0; rank < 3; ++rank) {
            int visits_from_rank = visits[18 * rank + index];
            recorded += visits_from_rank;
            int expected = in_range && rank == ((index - 2) / 4) % team ? 1 : 0;
            group_owners = group_owners && visits_from_rank == expected;
        }
        exactly_once = exactly_once && recorded == (in_range ? 1 : 0);
    }

    bool expected_team = true;
    for (int rank = 0; rank < team; ++rank)
        expected_team = expected_team && observed_team_sizes[rank] == team;

    checks.check("unroll-worksharing-visits", exactly_once);
    checks.check("unroll-worksharing-team", expected_team);
    checks.check("unroll-worksharing-group-owners", group_owners);
    checks.report();
    return checks.passed() ? 0 : 1;
}
