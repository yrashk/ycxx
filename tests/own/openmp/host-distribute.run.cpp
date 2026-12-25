// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: host-distribute-default-none host-distribute-one-visit host-distribute-static-chunks host-distribute-context

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    int values[4]{};
    int owners[4]{};
    int league_size = 0;
    int scratch = 101;
#pragma omp teams distribute num_teams(4) default(none) shared(values, owners, league_size) private(scratch)
    for (int i = 0; i < omp_get_num_teams(); ++i) {
        scratch = i + 1;
        values[i] = scratch;
        owners[i] = omp_get_team_num();
        if (omp_get_team_num() == 0) league_size = omp_get_num_teams();
    }

    bool distributed = league_size >= 1 && league_size <= 4 && scratch == 101;
    for (int i = 0; i < league_size && i < 4; ++i) distributed = distributed && values[i] == i + 1 && owners[i] == i;
    checks.check("host-distribute-default-none", distributed);

    int visits[13]{};
    int chunk_owners[13]{};
    int chunk_teams = 0;
#pragma omp teams num_teams(4)
    {
        if (omp_get_team_num() == 0) chunk_teams = omp_get_num_teams();
#pragma omp distribute dist_schedule(static, 2)
        for (int i = 0; i < 13; ++i) {
            ++visits[i];
            chunk_owners[i] = omp_get_team_num();
        }
    }
    bool visited = true;
    bool scheduled = chunk_teams >= 1 && chunk_teams <= 4;
    for (int i = 0; i < 13; ++i) {
        visited = visited && visits[i] == 1;
        if (chunk_teams > 0) scheduled = scheduled && chunk_owners[i] == (i / 2) % chunk_teams;
    }
    checks.check("host-distribute-one-visit", visited);
    checks.check("host-distribute-static-chunks", scheduled);
    checks.check("host-distribute-context", omp_get_num_teams() == 1 && omp_get_team_num() == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
