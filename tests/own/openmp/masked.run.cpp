// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: masked-team masked-default-primary masked-filter-zero masked-signed-filter-one masked-negative-filter
// CHECKS: masked-absent-filter orphaned-current-team masked-no-entry-barrier masked-no-exit-barrier

#include <omp.h>
#include "../coverage-checks.h"

void mark_orphaned(int& visits) noexcept {
#pragma omp masked
    {
        if (omp_get_thread_num() == 0 && omp_get_level() == 2)
            ++visits;
    }
}

void call_orphan_in_nested_team(int& visits) noexcept {
#pragma omp parallel num_threads(1)
    {
        mark_orphaned(visits);
    }
}

void publish_masked_phase(int& ready) noexcept {
#pragma omp atomic write release
    ready = 1;
}

void await_masked_phase(const int& ready) noexcept {
    int seen = 0;
    do {
#pragma omp atomic read acquire
        seen = ready;
    } while (seen == 0);
}

bool no_entry_barrier(int team) {
    int ready = 0;
    int payload = 0;
    int received = 0;
#pragma omp parallel
    {
        // The peer cannot encounter masked until its body has published the payload.
        if (omp_get_thread_num() == 1) {
            await_masked_phase(ready);
            received = payload;
        }
#pragma omp masked filter(0)
        {
            payload = 41;
            publish_masked_phase(ready);
        }
    }
    return ready == 1 && payload == 41 && (team == 2 ? received == 41 : received == 0);
}

bool no_exit_barrier(int team) {
    int ready = 0;
    int payload = 0;
    int received = 0;
#pragma omp parallel
    {
#pragma omp masked
        {
            if (omp_get_num_threads() > 1) {
                await_masked_phase(ready);
                received = payload;
            }
        }
        // The primary cannot finish its block until the peer has passed masked.
        if (omp_get_thread_num() == 1) {
            payload = 73;
            publish_masked_phase(ready);
        }
    }
    return team == 2 ? ready == 1 && received == 73 : ready == 0 && received == 0;
}

int main() {
    ycxx_test::Checks<9> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bare[2] = {};
    int zero[2] = {};
    int one[2] = {};
    int negative[2] = {};
    int absent[2] = {};
    bool context[2] = {};
    int orphan_visits = 0;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
        if (assigned)
            context[rank] = omp_get_num_threads() == team && omp_get_level() == 1;
#pragma omp masked
        {
            if (assigned)
                ++bare[rank];
        }
#pragma omp masked filter(0)
        {
            if (assigned)
                ++zero[rank];
        }
#pragma omp masked filter(+1)
        {
            if (assigned)
                ++one[rank];
        }
#pragma omp masked filter(-1)
        {
            if (assigned)
                ++negative[rank];
        }
#pragma omp masked filter(2)
        {
            if (assigned)
                ++absent[rank];
        }
        if (rank == team - 1)
            call_orphan_in_nested_team(orphan_visits);
    }
    checks.check("masked-team", context[0] && context[team - 1]);
    checks.check("masked-default-primary", bare[0] == 1 && bare[1] == 0);
    checks.check("masked-filter-zero", zero[0] == 1 && zero[1] == 0);
    checks.check("masked-signed-filter-one", one[0] == 0 && one[1] == (team == 2 ? 1 : 0));
    checks.check("masked-negative-filter", negative[0] == 0 && negative[1] == 0);
    checks.check("masked-absent-filter", absent[0] == 0 && absent[1] == 0);
    checks.check("orphaned-current-team", orphan_visits == 1);
    checks.check("masked-no-entry-barrier", no_entry_barrier(team));
    checks.check("masked-no-exit-barrier", no_exit_barrier(team));
    checks.report();
    return checks.passed() ? 0 : 1;
}
