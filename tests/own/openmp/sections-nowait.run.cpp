// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 20
// CHECKS: sections-nowait-exactly-once sections-nowait-peer-passes-while-section-runs sections-nowait-team-completes

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int notification = 0;
    int body_visits = 0;
    bool progress = false;
    bool continued[2]{};
#pragma omp parallel
    {
        int workers = omp_get_num_threads();
        int rank = omp_get_thread_num();
#pragma omp sections nowait
        {
#pragma omp section
            {
#pragma omp atomic update relaxed
                body_visits += 1;
                if (workers == 1) {
                    progress = true;
                } else {
                    int observed = 0;
                    double deadline = omp_get_wtime() + 5.0;
                    do {
#pragma omp atomic read acquire
                        observed = notification;
                    } while (observed == 0 && omp_get_wtime() < deadline);
                    progress = observed == 1;
                }
            }
        }
        // With one section, a two-thread team has a peer with no section to execute.
#pragma omp atomic write release
        notification = 1;
        if (rank >= 0 && rank < 2)
            continued[rank] = workers == team;
    }

    checks.check("sections-nowait-exactly-once", body_visits == 1);
    checks.check("sections-nowait-peer-passes-while-section-runs", progress);
    checks.check("sections-nowait-team-completes", continued[0] && continued[team - 1]);
    checks.report();
    return checks.passed() ? 0 : 1;
}
