// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: inactive-outer-inquiries active-inner-inquiries inactive-outer-restored
// CHECKS: active-outer-inquiries serialized-inner-inquiries active-outer-restored initial-task-restored

#include <omp.h>
#include "../coverage-checks.h"

bool matches_inquiries(int rank, int team, int level, int active) noexcept {
    return omp_get_thread_num() == rank && omp_get_num_threads() == team &&
           omp_get_level() == level && omp_get_active_level() == active &&
           (omp_in_parallel() != 0) == (active > 0);
}

void enter_inner(int* matches, int expected_team) noexcept {
#pragma omp parallel num_threads(2)
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2)
            matches[rank] = matches_inquiries(rank, expected_team, 2, 1) ? 1 : -1;
    }
}

int main() {
    omp_set_max_active_levels(1);
    ycxx_test::Checks<7> checks;
    bool inactive_before = false;
    bool inactive_after = false;
    int active_inner[2] = {};
#pragma omp parallel num_threads(1)
    {
        if (omp_get_thread_num() == 0) {
            inactive_before = matches_inquiries(0, 1, 1, 0);
            enter_inner(active_inner, 2);
            inactive_after = matches_inquiries(0, 1, 1, 0);
        }
    }
    checks.check("inactive-outer-inquiries", inactive_before);
    checks.check("active-inner-inquiries", active_inner[0] == 1 && active_inner[1] == 1);
    checks.check("inactive-outer-restored", inactive_after);

    bool active_before[2] = {};
    bool active_after[2] = {};
    int serialized_inner[4] = {};
#pragma omp parallel num_threads(2)
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2) {
            active_before[rank] = matches_inquiries(rank, 2, 1, 1);
            enter_inner(serialized_inner + 2 * rank, 1);
            active_after[rank] = matches_inquiries(rank, 2, 1, 1);
        }
    }
    checks.check("active-outer-inquiries", active_before[0] && active_before[1]);
    checks.check("serialized-inner-inquiries", serialized_inner[0] == 1 && serialized_inner[1] == 0 &&
                                               serialized_inner[2] == 1 && serialized_inner[3] == 0);
    checks.check("active-outer-restored", active_after[0] && active_after[1]);
    checks.check("initial-task-restored", matches_inquiries(0, 1, 0, 0));
    checks.report();
    return checks.passed() ? 0 : 1;
}
