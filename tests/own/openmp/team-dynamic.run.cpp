// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: positive-thread-limit initial-task-disables-dynamic serialized-task-setting-restored
// CHECKS: initial-task-enables-dynamic dynamic-team-bounds
// CHECKS: implicit-tasks-inherit-dynamic implicit-tasks-disable-dynamic nested-tasks-inherit-dynamic-setting
// CHECKS: nested-tasks-enable-dynamic implicit-task-setting-restored initial-task-setting-restored thread-limit-consistency

#include <omp.h>
#include "../coverage-checks.h"

struct DynamicObservations {
    int team_size;
    int outer_limit;
    int inner_limit;
    bool outer_inherited;
    bool outer_disabled;
    bool inner_inherited;
    bool inner_enabled;
    bool outer_restored;
};

void observe_nested(DynamicObservations* observed) noexcept {
#pragma omp parallel num_threads(1)
    {
        if (omp_get_thread_num() == 0) {
            observed->inner_limit = omp_get_thread_limit();
            observed->inner_inherited = omp_get_level() == 2 && omp_get_dynamic() == 0;
            omp_set_dynamic(1);
            observed->inner_enabled = omp_get_dynamic() != 0;
        }
    }
}

int main() {
    ycxx_test::Checks<12> checks;
    int initial_limit = omp_get_thread_limit();
    checks.check("positive-thread-limit", initial_limit > 0);
    omp_set_max_active_levels(2);
    omp_set_dynamic(0);
    checks.check("initial-task-disables-dynamic", omp_get_dynamic() == 0);
#pragma omp parallel num_threads(1)
    {
        omp_set_dynamic(1);
    }
    checks.check("serialized-task-setting-restored", omp_get_dynamic() == 0);
    omp_set_dynamic(1);
    checks.check("initial-task-enables-dynamic", omp_get_dynamic() != 0);

    DynamicObservations observations[3] = {};
#pragma omp parallel num_threads(3)
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3) {
            DynamicObservations* observed = &observations[rank];
            observed->team_size = omp_get_num_threads();
            observed->outer_limit = omp_get_thread_limit();
            observed->outer_inherited = omp_get_dynamic() != 0;
            omp_set_dynamic(0);
            observed->outer_disabled = omp_get_dynamic() == 0;
            observe_nested(observed);
            observed->outer_restored = omp_get_dynamic() == 0;
        }
    }

    int team_size = observations[0].team_size;
    bool in_bounds = team_size > 0 && team_size <= 3 && team_size <= initial_limit;
    bool have_primary = team_size > 0;
    bool outer_inherited = have_primary;
    bool outer_disabled = have_primary;
    bool inner_inherited = have_primary;
    bool inner_enabled = have_primary;
    bool outer_restored = have_primary;
    bool consistent_limit = have_primary && omp_get_thread_limit() == initial_limit;
    for (int rank = 0; rank < 3; ++rank) {
        const DynamicObservations& observed = observations[rank];
        if (rank < team_size) {
            in_bounds = in_bounds && observed.team_size == team_size;
            outer_inherited = outer_inherited && observed.outer_inherited;
            outer_disabled = outer_disabled && observed.outer_disabled;
            inner_inherited = inner_inherited && observed.inner_inherited;
            inner_enabled = inner_enabled && observed.inner_enabled;
            outer_restored = outer_restored && observed.outer_restored;
            consistent_limit = consistent_limit && observed.outer_limit == initial_limit &&
                               observed.inner_limit == initial_limit;
        } else {
            in_bounds = in_bounds && observed.team_size == 0;
        }
    }
    checks.check("dynamic-team-bounds", in_bounds);
    checks.check("implicit-tasks-inherit-dynamic", outer_inherited);
    checks.check("implicit-tasks-disable-dynamic", outer_disabled);
    checks.check("nested-tasks-inherit-dynamic-setting", inner_inherited);
    checks.check("nested-tasks-enable-dynamic", inner_enabled);
    checks.check("implicit-task-setting-restored", outer_restored);
    checks.check("initial-task-setting-restored", omp_get_dynamic() != 0);
    checks.check("thread-limit-consistency", consistent_limit);
    checks.report();
    return checks.passed() ? 0 : 1;
}
