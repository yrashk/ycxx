// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: direct-team-size first-phase-visibility repeated-phase-visibility nested-orphan-team-binding
// CHECKS: serialized-nested-team-binding serialized-team-barriers

#include <omp.h>
#include "../coverage-checks.h"

void wait_for_current_team() noexcept {
    _Pragma("omp barrier")
}

void exchange_in_nested_team(int requested, int* slots, bool* matches) noexcept {
    omp_set_num_threads(requested);
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < requested;
        int peer = (rank + 1) % requested;
        bool first_visible = false;
        if (assigned)
            slots[rank] = 20 + rank;
        wait_for_current_team();
        if (assigned)
            first_visible = slots[peer] == 20 + peer;
        wait_for_current_team();
        if (assigned)
            slots[rank] = 40 + rank;
        wait_for_current_team();
        if (assigned) {
            matches[rank] = first_visible && slots[peer] == 40 + peer &&
                            omp_get_num_threads() == requested && omp_get_level() == 2;
        }
    }
}

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(2);
    int limit = omp_get_thread_limit();
    int team = limit >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int slots[2] = {};
    int observed_teams[2] = {};
    bool first_visible[2] = {};
    bool repeated_visible[2] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
        int peer = (rank + 1) % team;
        bool first_matches = false;
        bool later_match = true;
        for (int phase = 1; phase <= 16; ++phase) {
            if (assigned)
                slots[rank] = phase * 10 + rank;
#pragma omp barrier
            if (assigned) {
                bool phase_visible = slots[peer] == phase * 10 + peer;
                if (phase == 1)
                    first_matches = phase_visible;
                else
                    later_match = later_match && phase_visible;
            }
#pragma omp barrier
        }
        if (assigned) {
            observed_teams[rank] = omp_get_num_threads();
            first_visible[rank] = first_matches;
            repeated_visible[rank] = later_match;
        }
    }
    checks.check("direct-team-size", observed_teams[0] == team && observed_teams[team - 1] == team);
    checks.check("first-phase-visibility", first_visible[0] && first_visible[team - 1]);
    checks.check("repeated-phase-visibility", repeated_visible[0] && repeated_visible[team - 1]);

    // One outer peer may still be live while the primary uses a two-thread inner team.
    int nested_team = limit >= 3 ? 2 : 1;
    int nested_slots[2] = {};
    bool nested_matches[2] = {};
    int serialized_nested_slot = 0;
    bool serialized_nested_match = false;
#pragma omp parallel
    {
        if (omp_get_thread_num() == 0) {
            exchange_in_nested_team(nested_team, nested_slots, nested_matches);
            exchange_in_nested_team(1, &serialized_nested_slot, &serialized_nested_match);
        }
    }
    checks.check("nested-orphan-team-binding", nested_matches[0] && nested_matches[nested_team - 1]);
    checks.check("serialized-nested-team-binding", serialized_nested_match);

    omp_set_max_active_levels(0);
    bool serialized = false;
#pragma omp parallel num_threads(2)
    {
        wait_for_current_team();
#pragma omp barrier
        if (omp_get_thread_num() == 0) {
            serialized = omp_get_num_threads() == 1 && omp_get_level() == 1 &&
                         omp_get_active_level() == 0 && !omp_in_parallel();
        }
    }
    checks.check("serialized-team-barriers", serialized);
    checks.report();
    return checks.passed() ? 0 : 1;
}
