// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: flush-default-publication flush-seq-cst-publication flush-acquire-release-publication flush-acq-rel-publication

#include <omp.h>
#include "../coverage-checks.h"

enum FlushForm { default_order, sequential, separate_orders, combined_order };

void publication_fence(FlushForm form, bool publishing) noexcept {
    if (form == default_order) {
#pragma omp flush
    } else if (form == sequential) {
#pragma omp flush seq_cst
    } else if (form == combined_order) {
#pragma omp flush acq_rel
    } else if (publishing) {
#pragma omp flush release
    } else {
#pragma omp flush acquire
    }
}

bool publishes(FlushForm form, int expected_team, int value) noexcept {
    int ready = 0;
    int payload = 0;
    int observed = 0;
    int formed_team = 0;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int workers = omp_get_num_threads();
        if (rank == 0) {
            formed_team = workers;
#pragma omp atomic write relaxed
            payload = value;
            publication_fence(form, true);
#pragma omp atomic write relaxed
            ready = 1;
        }
        if (rank == 1 || workers == 1) {
            int notification = 0;
            do {
#pragma omp atomic read relaxed
                notification = ready;
            } while (notification == 0);
            publication_fence(form, false);
#pragma omp atomic read relaxed
            observed = payload;
        }
    }
    return formed_team == expected_team && observed == value;
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    checks.check("flush-default-publication", publishes(default_order, team, 31));
    checks.check("flush-seq-cst-publication", publishes(sequential, team, 43));
    checks.check("flush-acquire-release-publication", publishes(separate_orders, team, 59));
    checks.check("flush-acq-rel-publication", publishes(combined_order, team, 71));
    checks.report();
    return checks.passed() ? 0 : 1;
}
