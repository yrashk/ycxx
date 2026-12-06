// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: acq-rel-round-trip acq-rel-publication

#include <omp.h>
#include "../coverage-checks.h"

int read_acq_rel(const int& source) noexcept {
    int value = 0;
#pragma omp atomic read acq_rel
    value = source;
    return value;
}

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int ready = 0;
    int payload = 0;
    int received = 0;
    bool team_matches = false;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank == 0) {
            int actual = omp_get_num_threads();
            team_matches = actual == team && omp_get_level() == 1;
            payload = 67;
#pragma omp atomic write acq_rel
            ready = 1;
            if (actual == 1 && read_acq_rel(ready) == 1)
                received = payload;
        } else if (rank == 1) {
            while (read_acq_rel(ready) == 0) {
            }
            received = payload;
        }
    }
    checks.check("acq-rel-round-trip", read_acq_rel(ready) == 1);
    checks.check("acq-rel-publication", team_matches && received == 67);
    checks.report();
    return checks.passed() ? 0 : 1;
}
