// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: supported-active-levels clamp-to-supported-active-levels initial-thread-request initial-active-cap
// CHECKS: default-request-team child-controls-inherited active-inner-team active-cap-serializes
// CHECKS: cap-below-active-depth inner-setters-are-local initial-task-controls-restored
// CHECKS: explicit-team-override explicit-request-preserved zero-cap-serializes-host inactive-task-controls-restored

#include <omp.h>
#include "../coverage-checks.h"

struct InnerObservations {
    bool members[3];
    bool lowered_cap[3];
    bool setters[3];
};

void observe_inner(InnerObservations* observed, int expected_team, int expected_active) noexcept {
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3) {
            observed->members[rank] = omp_get_num_threads() == expected_team && omp_get_level() == 2 &&
                                      omp_get_active_level() == expected_active && omp_in_parallel() != 0 &&
                                      omp_get_max_active_levels() == expected_active;
            omp_set_max_active_levels(0);
            observed->lowered_cap[rank] = omp_get_max_active_levels() == expected_active;
            omp_set_num_threads(4);
            omp_set_max_active_levels(2);
            observed->setters[rank] = omp_get_max_threads() == 4 && omp_get_max_active_levels() == 2;
        }
    }
}

int main() {
    ycxx_test::Checks<15> checks;
    int supported = omp_get_supported_active_levels();
    checks.check("supported-active-levels", supported >= 2);
    omp_set_max_active_levels(2147483647);
    checks.check("clamp-to-supported-active-levels", omp_get_max_active_levels() == supported);

    omp_set_num_threads(2);
    omp_set_max_active_levels(2);
    checks.check("initial-thread-request", omp_get_max_threads() == 2);
    checks.check("initial-active-cap", omp_get_max_active_levels() == 2);

    bool outer_team[2] = {};
    int inherited_request[2] = {};
    int inherited_cap[2] = {};
    bool outer_restored[2] = {};
    InnerObservations active = {};
    InnerObservations serialized = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2) {
            outer_team[rank] = omp_get_num_threads() == 2 && omp_get_level() == 1 && omp_get_active_level() == 1;
            inherited_request[rank] = omp_get_max_threads();
            inherited_cap[rank] = omp_get_max_active_levels();
            if (rank == 0) {
                omp_set_num_threads(3);
                observe_inner(&active, 3, 2);
                outer_restored[rank] = omp_get_max_threads() == 3 && omp_get_max_active_levels() == 2;
            } else {
                omp_set_num_threads(2);
                omp_set_max_active_levels(1);
                observe_inner(&serialized, 1, 1);
                outer_restored[rank] = omp_get_max_threads() == 2 && omp_get_max_active_levels() == 1;
            }
        }
    }
    checks.check("default-request-team", outer_team[0] && outer_team[1]);
    checks.check("child-controls-inherited", inherited_request[0] > 0 && inherited_request[0] == inherited_request[1] &&
                                             inherited_cap[0] == 2 && inherited_cap[1] == 2);
    checks.check("active-inner-team", active.members[0] && active.members[1] && active.members[2]);
    checks.check("active-cap-serializes", serialized.members[0] && !serialized.members[1] && !serialized.members[2]);
    checks.check("cap-below-active-depth", active.lowered_cap[0] && active.lowered_cap[1] && active.lowered_cap[2] &&
                                            serialized.lowered_cap[0]);
    checks.check("inner-setters-are-local", active.setters[0] && active.setters[1] && active.setters[2] &&
                                           serialized.setters[0] && outer_restored[0] && outer_restored[1]);
    checks.check("initial-task-controls-restored", omp_get_max_threads() == 2 && omp_get_max_active_levels() == 2);

    bool explicit_members[3] = {};
    bool explicit_requests[3] = {};
    int expected_request = inherited_request[0];
#pragma omp parallel num_threads(3)
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3) {
            explicit_members[rank] = omp_get_num_threads() == 3;
            explicit_requests[rank] = omp_get_max_threads() == expected_request;
        }
    }
    checks.check("explicit-team-override", explicit_members[0] && explicit_members[1] && explicit_members[2]);
    checks.check("explicit-request-preserved", explicit_requests[0] && explicit_requests[1] && explicit_requests[2] &&
                                              omp_get_max_threads() == 2);

    omp_set_max_active_levels(0);
    bool inactive = false;
#pragma omp parallel num_threads(3)
    {
        if (omp_get_thread_num() == 0) {
            inactive = omp_get_num_threads() == 1 && omp_get_level() == 1 && omp_get_active_level() == 0 &&
                       !omp_in_parallel() && omp_get_max_active_levels() == 0;
            omp_set_num_threads(5);
            omp_set_max_active_levels(2);
        }
    }
    checks.check("zero-cap-serializes-host", inactive);
    checks.check("inactive-task-controls-restored", omp_get_max_threads() == 2 && omp_get_max_active_levels() == 0 &&
                                                    omp_get_level() == 0 && omp_get_active_level() == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
