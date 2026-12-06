// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: initial-inquiries default-team-inquiries explicit-team-inquiries shared-writes restored-inquiries

#include <omp.h>
#include "../coverage-checks.h"

static_assert(noexcept(omp_get_thread_num()));
static_assert(noexcept(omp_get_num_threads()));
static_assert(noexcept(omp_get_level()));
static_assert(noexcept(omp_get_active_level()));
static_assert(noexcept(omp_in_parallel()));

#define TEAM_SIZE 3
#define PARALLEL_REGION _Pragma("omp parallel num_threads(TEAM_SIZE)")

bool initial_inquiries() noexcept {
    return omp_get_thread_num() == 0 && omp_get_num_threads() == 1 &&
           omp_get_level() == 0 && omp_get_active_level() == 0 && !omp_in_parallel();
}

int main() {
    ycxx_test::Checks<5> checks;
    checks.check("initial-inquiries", initial_inquiries());

    bool default_team_matches = false;
#pragma omp parallel
    {
        if (omp_get_thread_num() == 0) {
            int team = omp_get_num_threads();
            int active = team > 1 ? 1 : 0;
            default_team_matches = team >= 1 && omp_get_level() == 1 &&
                                   omp_get_active_level() == active &&
                                   (omp_in_parallel() != 0) == (active != 0);
        }
    }
    checks.check("default-team-inquiries", default_team_matches);

    bool inquiry_matches[3] = {};
    int values[3] = {};
    int shared_base = 40;
    PARALLEL_REGION
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3) {
            inquiry_matches[rank] = omp_get_num_threads() == 3 && omp_get_level() == 1 &&
                                    omp_get_active_level() == 1 && omp_in_parallel() != 0;
            values[rank] = shared_base + rank;
        }
    }
    checks.check("explicit-team-inquiries", inquiry_matches[0] && inquiry_matches[1] && inquiry_matches[2]);
    checks.check("shared-writes", values[0] == 40 && values[1] == 41 && values[2] == 42);
    checks.check("restored-inquiries", initial_inquiries());
    checks.report();
    return checks.passed() ? 0 : 1;
}
