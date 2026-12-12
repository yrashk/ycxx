// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: flush-list-publication-team flush-named-payload-publication flush-macro-pointer-variable

#include <omp.h>
#include "../coverage-checks.h"

#define PUBLICATION_NAMES payload, epoch, ready, address

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int payload = 0;
    int epoch = 0;
    int ready = 0;
    int stable_value = 83;
    int* address = &stable_value;
    int received_payload = 0;
    int received_epoch = 0;
    bool pointer_unchanged = false;
    int formed_team = 0;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int workers = omp_get_num_threads();
        if (rank == 0) {
            formed_team = workers;
#pragma omp atomic write relaxed
            payload = 47;
#pragma omp atomic write relaxed
            epoch = 19;
#pragma omp flush(payload, epoch, ready, address)
#pragma omp atomic write relaxed
            ready = 1;
        }
        if (rank == 1 || workers == 1) {
            int notification = 0;
            do {
#pragma omp atomic read relaxed
                notification = ready;
            } while (notification == 0);

#pragma omp flush(PUBLICATION_NAMES)
#pragma omp atomic read relaxed
            received_payload = payload;
#pragma omp atomic read relaxed
            received_epoch = epoch;
            pointer_unchanged = address == &stable_value && *address == 83;
        }
    }

    checks.check("flush-list-publication-team", formed_team == team);
    checks.check("flush-named-payload-publication", received_payload == 47 && received_epoch == 19);
    checks.check("flush-macro-pointer-variable", pointer_unchanged);
    checks.report();
    return checks.passed() ? 0 : 1;
}
