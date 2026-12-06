// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: numeric-none-update named-hint-add-write named-hint-or-read contended-team contended-hinted-increments

#include <omp.h>
#include "../coverage-checks.h"

constexpr int updates = 8192;

int main() {
    ycxx_test::Checks<5> checks;
    int numeric = 3;
#pragma omp atomic update hint(0)
    numeric += 7;
    checks.check("numeric-none-update", numeric == 10);

    int written = 0;
#pragma omp atomic write hint(omp_sync_hint_uncontended + omp_sync_hint_nonspeculative)
    written = 29;
    checks.check("named-hint-add-write", written == 29);

    int source = 67;
    int read = 0;
#pragma omp atomic hint(omp_sync_hint_contended | omp_sync_hint_speculative) read acquire
    read = source;
    checks.check("named-hint-or-read", read == 67);

    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int total = 11;
    bool context[2] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < team) {
            context[rank] = omp_get_num_threads() == team && omp_get_level() == 1;
        }
#pragma omp barrier
        for (int i = 0; i < updates; ++i) {
#pragma omp atomic update relaxed hint(2)
            ++total;
        }
    }
    checks.check("contended-team", context[0] && context[team - 1]);
    checks.check("contended-hinted-increments", total == 11 + team * updates);
    checks.report();
    return checks.passed() ? 0 : 1;
}
