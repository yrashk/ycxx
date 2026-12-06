// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: literal-bound-visits literal-bound-team local-bound-visits cyclic-owners macro-team-size
// CHECKS: zero-bound-no-visits enclosing-team-request

#include <omp.h>
#include "../coverage-checks.h"

#define SINGLE_TEAM_SIZE 1
#define CHUNK_TEAM_SIZE 2

void record_combined_visit(int index, int* visits, int* owners, int* teams) noexcept {
    ++visits[index];
    owners[index] = omp_get_thread_num() + 1;
    teams[index] = omp_get_level() == 1 ? omp_get_num_threads() : -1;
}

void check_cyclic(ycxx_test::Checks<7>& checks, int bound, int team) {
    int visits[8] = {};
    int owners[8] = {};
    int teams[8] = {};
    if (team == CHUNK_TEAM_SIZE) {
#pragma omp parallel for num_threads(CHUNK_TEAM_SIZE) schedule(static, 2) shared(visits, owners, teams)
        for (int i = 0; i != bound; ++i) {
            record_combined_visit(i, visits, owners, teams);
        }
    } else {
#pragma omp parallel for num_threads(SINGLE_TEAM_SIZE) schedule(static, 2) shared(visits, owners, teams)
        for (int i = 0; i != bound; ++i) {
            record_combined_visit(i, visits, owners, teams);
        }
    }

    bool visits_match = true;
    bool owners_match = true;
    bool teams_match = true;
    for (int i = 0; i < 8; ++i) {
        visits_match = visits_match && visits[i] == (i < bound ? 1 : 0);
        owners_match = owners_match && owners[i] == (i < bound ? (i / 2) % team + 1 : 0);
        teams_match = teams_match && teams[i] == (i < bound ? team : 0);
    }
    if (bound == 0) {
        checks.check("zero-bound-no-visits", visits_match && owners_match && teams_match);
    } else {
        checks.check("local-bound-visits", visits_match);
        checks.check("cyclic-owners", owners_match);
        checks.check("macro-team-size", teams_match);
    }
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(1);

    int visits[8] = {};
    int owners[8] = {};
    int teams[8] = {};
#pragma omp parallel for shared(visits, owners, teams) schedule(static) num_threads(SINGLE_TEAM_SIZE)
    for (int i = 0; i != 7; ++i) {
        record_combined_visit(i, visits, owners, teams);
    }
    bool contiguous_visits = visits[7] == 0;
    bool contiguous_team = owners[7] == 0 && teams[7] == 0;
    for (int i = 0; i < 7; ++i) {
        contiguous_visits = contiguous_visits && visits[i] == 1;
        contiguous_team = contiguous_team && owners[i] == 1 && teams[i] == 1;
    }
    checks.check("literal-bound-visits", contiguous_visits);
    checks.check("literal-bound-team", contiguous_team);

    int team = omp_get_thread_limit() >= CHUNK_TEAM_SIZE ? CHUNK_TEAM_SIZE : SINGLE_TEAM_SIZE;
    check_cyclic(checks, 7, team);
    check_cyclic(checks, 0, team);
    checks.check("enclosing-team-request", omp_get_max_threads() == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
