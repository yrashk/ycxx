// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: single-team-context plain-exactly-once plain-barrier-visibility helper-repeat-exactly-once
// CHECKS: helper-barrier-visibility nowait-exactly-once nowait-peer-publication

#include <omp.h>
#include "../coverage-checks.h"

bool one_execution(const int* marks, int base, int team) noexcept {
    int executions = 0;
    for (int rank = 0; rank < 2; ++rank) {
        if (marks[rank] == 0)
            continue;
        if (rank >= team || marks[rank] != base + rank)
            return false;
        ++executions;
    }
    return executions == 1;
}

void mark_single_in_helper(int* marks, int base) noexcept {
#pragma omp single
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2)
            marks[rank] += base + rank;
    }
}

int await_peer(int& ready) noexcept {
    int publisher = 0;
    do {
#pragma omp atomic read acquire
        publisher = ready;
    } while (publisher == 0);
    return publisher;
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int plain[2] = {};
    int first_helper[2] = {};
    int second_helper[2] = {};
    bool team_context[2] = {};
    bool plain_visible[2] = {};
    bool first_helper_visible[2] = {};
    bool second_helper_visible[2] = {};
    int nowait_runs[2] = {};
    bool nowait_finished[2] = {};
    int peer_messages[2] = {};
    int ready = 0;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
        if (assigned) {
            team_context[rank] = omp_get_num_threads() == team && omp_get_level() == 1;
        }
#pragma omp single
        {
            if (assigned)
                plain[rank] += 40 + rank;
        }
        if (assigned)
            plain_visible[rank] = one_execution(plain, 40, team);

        mark_single_in_helper(first_helper, 60);
        if (assigned)
            first_helper_visible[rank] = one_execution(first_helper, 60, team);

        mark_single_in_helper(second_helper, 80);
        if (assigned)
            second_helper_visible[rank] = one_execution(second_helper, 80, team);

        bool selected = false;
#pragma omp single nowait
        {
            selected = true;
            if (assigned) {
                ++nowait_runs[rank];
                if (omp_get_num_threads() == 1) {
                    nowait_finished[rank] = true;
                } else {
                    int publisher = await_peer(ready);
                    nowait_finished[rank] = publisher > 0 && publisher <= team && publisher != rank + 1 &&
                                            peer_messages[publisher - 1] == 100 + publisher;
                }
            }
        }
        if (!selected && assigned) {
            // This task cannot publish until it has continued past the single construct.
            peer_messages[rank] = 101 + rank;
#pragma omp atomic write release
            ready = rank + 1;
        }
    }

    int last = team - 1;
    checks.check("single-team-context", team_context[0] && team_context[last]);
    checks.check("plain-exactly-once", one_execution(plain, 40, team));
    checks.check("plain-barrier-visibility", plain_visible[0] && plain_visible[last]);
    checks.check("helper-repeat-exactly-once", one_execution(first_helper, 60, team) &&
                                              one_execution(second_helper, 80, team));
    checks.check("helper-barrier-visibility", first_helper_visible[0] && first_helper_visible[last] &&
                                              second_helper_visible[0] && second_helper_visible[last]);
    checks.check("nowait-exactly-once", nowait_runs[0] + nowait_runs[1] == 1);
    checks.check("nowait-peer-publication", (nowait_finished[0] || nowait_finished[1]) &&
                                            (team == 1 ? ready == 0 : ready > 0));
    checks.report();
    return checks.passed() ? 0 : 1;
}
