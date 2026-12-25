#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(4);
    const int outside_limit = omp_get_thread_limit();
    omp_set_num_teams(3);
    checks.check("host-teams-upper-bound", omp_get_max_teams() == 3);

    int defaults = 0;
#pragma omp teams
    if (omp_get_team_num() == 0) defaults = omp_get_num_teams();

    int team_sizes[4]{};
    int thread_limits[4]{};
    int league_sizes[4]{};
    int nested_numbers[4]{};
#pragma omp teams num_teams(4) thread_limit(2)
    {
        const int team = omp_get_team_num();
#pragma omp parallel num_threads(4)
#pragma omp masked
        {
            team_sizes[team] = omp_get_num_threads();
            thread_limits[team] = omp_get_thread_limit();
            league_sizes[team] = omp_get_num_teams();
            nested_numbers[team] = omp_get_team_num() + 1;
        }
    }
    const int count = league_sizes[0];
#if EXPECT_CLANG_TEAMS
    const bool requested = count >= 1 && count <= 4 && count <= outside_limit &&
                           (outside_limit != 1 || count == 1);
#else
    const bool requested = count == 4;
#endif
    checks.check("host-teams-explicit-count", requested && defaults >= 1 && defaults <= 3);
    bool owners = requested;
    bool limited = requested;
    for (int i = 0; i < count && i < 4; ++i) {
        owners = owners && league_sizes[i] == count && nested_numbers[i] == i + 1;
        limited = limited && thread_limits[i] == 2;
#if EXPECT_CLANG_TEAMS
        limited = limited && team_sizes[i] >= 1 && team_sizes[i] <= 2 && team_sizes[i] <= outside_limit;
#else
        limited = limited && team_sizes[i] == 2;
#endif
    }
    checks.check("host-teams-nested-inquiries", owners);
    checks.check("host-teams-thread-limit", limited);
    checks.check("host-teams-restored", omp_get_team_num() == 0 && omp_get_num_teams() == 1 &&
                 omp_get_thread_limit() == outside_limit && omp_get_max_threads() == 4);
    checks.report();
    return checks.passed() ? 0 : 1;
}
