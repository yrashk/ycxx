// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: loop-default-teams loop-explicit-teams loop-thread-in-teams loop-thread-in-parallel

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    int defaults[8]{};
    int explicit_teams[8]{};
    int thread_results[4]{};
    int team_count = 0;
#pragma omp teams num_teams(4)
    {
        const int team = omp_get_team_num();
        if (team == 0) team_count = omp_get_num_teams();
#pragma omp loop
        for (int i = 0; i < 8; ++i) ++defaults[i];
#pragma omp loop bind(teams)
        for (int i = 0; i < 8; ++i) explicit_teams[i] += 2;
#pragma omp loop bind(thread)
        for (int i = 0; i < 8; ++i) thread_results[team] += i + 1;
    }
    bool default_once = true;
    bool explicit_once = true;
    for (int i = 0; i < 8; ++i) {
        default_once = default_once && defaults[i] == 1;
        explicit_once = explicit_once && explicit_teams[i] == 2;
    }
    checks.check("loop-default-teams", default_once);
    checks.check("loop-explicit-teams", explicit_once);
    bool each_team = team_count >= 1 && team_count <= 4;
    for (int team = 0; team < team_count && team < 4; ++team) each_team = each_team && thread_results[team] == 36;
    checks.check("loop-thread-in-teams", each_team);

    int threads = 0;
    int thread_sums[2]{};
#pragma omp parallel num_threads(2)
    {
        const int rank = omp_get_thread_num();
        if (rank == 0) threads = omp_get_num_threads();
#pragma omp loop bind(thread)
        for (int i = 0; i < 8; ++i) thread_sums[rank] += i + 1;
    }
    bool each_thread = threads >= 1 && threads <= 2;
    for (int rank = 0; rank < threads && rank < 2; ++rank) each_thread = each_thread && thread_sums[rank] == 36;
    checks.check("loop-thread-in-parallel", each_thread);
    checks.report();
    return checks.passed() ? 0 : 1;
}
