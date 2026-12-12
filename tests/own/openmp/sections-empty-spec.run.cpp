// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: sections-empty-region-continuation sections-empty-first-marker sections-empty-trailing-marker

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    bool continued[2]{};
    int first_visits = 0;
    int trailing_visits = 0;
    bool past_first[2]{};
    bool past_trailing[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
#pragma omp sections
        {
        }
        if (rank >= 0 && rank < 2)
            continued[rank] = omp_get_num_threads() == team;

#pragma omp sections
        {
#pragma omp section
#pragma omp section
            {
#pragma omp atomic update relaxed
                first_visits += 1;
            }
        }
        int after_first = 0;
#pragma omp atomic read relaxed
        after_first = first_visits;
        if (rank >= 0 && rank < 2)
            past_first[rank] = after_first == 1;

#pragma omp sections
        {
            {
#pragma omp atomic update relaxed
                trailing_visits += 1;
            }
#pragma omp section
        }
        int after_trailing = 0;
#pragma omp atomic read relaxed
        after_trailing = trailing_visits;
        if (rank >= 0 && rank < 2)
            past_trailing[rank] = after_trailing == 1;
    }

    checks.check("sections-empty-region-continuation", continued[0] && continued[team - 1]);
    checks.check("sections-empty-first-marker", first_visits == 1 && past_first[0] && past_first[team - 1]);
    checks.check("sections-empty-trailing-marker", trailing_visits == 1 && past_trailing[0] &&
                 past_trailing[team - 1]);
    checks.report();
    return checks.passed() ? 0 : 1;
}
