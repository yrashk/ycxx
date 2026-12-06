// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: equality-if-success equality-if-no-write equality-ternary-success equality-ternary-no-write equality-stronger-failure-contended equality-stronger-failure-no-write equality-failure-acquire-publication

#include <omp.h>
#include "../coverage-checks.h"

void replace_if_equal(int& value, int expected) noexcept {
#pragma omp atomic compare release fail(relaxed)
    value = value == expected ? 37 : value;
}

bool observe_failed_compare(int team) noexcept {
    int notification = 0;
    int payload = 0;
    int received = 0;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank == 0) {
#pragma omp atomic write relaxed
            payload = 211;
#pragma omp atomic write release
            notification = 1;
        } else if (rank == 1) {
            int ready = 0;
            do {
#pragma omp atomic read relaxed
                ready = notification;
            } while (ready != 1);

            // The relaxed read observes readiness. The failed compare acquires the publication.
            int unpublished = 0;
#pragma omp atomic compare relaxed fail(acquire)
            if (notification == unpublished) {
                notification = 7;
            }
#pragma omp atomic read relaxed
            received = payload;
        }
    }
    if (team == 1)
        return notification == 1 && payload == 211;
    return notification == 1 && received == 211;
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int item = -41;
    int expected = -41;
#pragma omp atomic compare
    if (item == expected) {
        item = 63;
    }
    checks.check("equality-if-success", item == 63);
#pragma omp atomic compare
    if (item == expected) {
        item = 15;
    }
    checks.check("equality-if-no-write", item == 63);

    int matching = -35;
    int different = 18;
    replace_if_equal(matching, -35);
    replace_if_equal(different, -35);
    checks.check("equality-ternary-success", matching == 37);
    checks.check("equality-ternary-no-write", different == 18);

    int contended = -11;
    int pending = -11;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        for (int i = 0; i < 32; ++i) {
            if ((rank + i) % 2 == 0) {
#pragma omp atomic compare acquire fail(seq_cst)
                if (contended == pending) {
                    contended = 71;
                }
            } else {
#pragma omp atomic compare acquire fail(seq_cst)
                contended = contended == pending ? 93 : contended;
            }
        }
    }
    int winner = contended;
    checks.check("equality-stronger-failure-contended", winner == 71 || winner == 93);
#pragma omp atomic compare acquire fail(seq_cst)
    contended = contended == pending ? 56 : contended;
    checks.check("equality-stronger-failure-no-write", contended == winner);

    checks.check("equality-failure-acquire-publication", observe_failed_compare(team));
    checks.report();
    return checks.passed() ? 0 : 1;
}
