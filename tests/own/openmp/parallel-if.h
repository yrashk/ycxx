#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(2);
    int request = 0;
    int inactive = 0;
#pragma omp parallel if(parallel: request) num_threads(2)
    {
        inactive = omp_get_level() == 1 && omp_get_active_level() == 0 &&
                   omp_get_num_threads() == 1 && omp_get_thread_num() == 0;
    }
    checks.check("parallel-if-inactive", inactive == 1);

    int actual = 0;
    int active = 0;
    request = 2;
#pragma omp parallel if(request == 2) num_threads(2)
#pragma omp masked
    {
        actual = omp_get_num_threads();
        active = omp_get_active_level();
    }
    checks.check("parallel-if-active", actual >= 1 && actual <= 2 &&
                 (omp_get_thread_limit() < 2 || actual == 2) && active == (actual > 1 ? 1 : 0));

    int first = 0;
    int second = 0;
#pragma omp parallel sections if(0) num_threads(2)
    {
#pragma omp section
        { first = 10 + omp_get_num_threads(); }
#pragma omp section
        { second = 20 + omp_get_level(); }
    }
    checks.check("parallel-if-sections", first == 11 && second == 21);

    int team_count = 0;
    int teams[2]{};
    request = 0;
#pragma omp teams num_teams(2)
    {
        const int rank = omp_get_team_num();
        if (rank == 0) team_count = omp_get_num_teams();
#pragma omp parallel if(parallel: request) num_threads(2)
        {
            teams[rank] = omp_get_num_threads() == 1 && omp_get_level() == 1 &&
                          omp_get_active_level() == 0 && omp_get_team_num() == (EXPECT_CLANG_SERIAL_TEAMS ? 0 : rank);
        }
    }
    bool league = team_count >= 1 && team_count <= 2;
    for (int team = 0; team < team_count && team < 2; ++team) league = league && teams[team] == 1;
    checks.check("parallel-if-league", league);
    checks.check("parallel-if-restored", omp_get_level() == 0 && omp_get_active_level() == 0 &&
                 omp_get_max_threads() == 2 && omp_get_num_teams() == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
