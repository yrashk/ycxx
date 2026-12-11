// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: associated-single-exactly-once associated-single-team associated-single-nowait-join associated-masked-primary associated-masked-filter associated-for-exact-visits associated-for-team associated-for-static-chunks

#include <omp.h>
#include "../coverage-checks.h"

constexpr int max_team = 3;
constexpr int slots_per_rank = 10;

void record_executor(int* visits, int* sizes) noexcept {
    int rank = omp_get_thread_num();
    if (rank >= 0 && rank < max_team) {
        ++visits[rank];
        sizes[rank] = omp_get_num_threads();
    }
}

int total_visits(const int* visits) noexcept {
    return visits[0] + visits[1] + visits[2];
}

bool from_bound_team(const int* visits, const int* sizes, int team) noexcept {
    for (int rank = 0; rank < max_team; ++rank) {
        if (visits[rank] != 0 && (rank >= team || sizes[rank] != team))
            return false;
    }
    return total_visits(visits) > 0;
}

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < max_team ? limit : max_team;
    omp_set_num_threads(team);

    int single_visits[max_team]{};
    int single_sizes[max_team]{};
#pragma omp parallel
#pragma omp single
    {
        record_executor(single_visits, single_sizes);
    }
    checks.check("associated-single-exactly-once", total_visits(single_visits) == 1);
    checks.check("associated-single-team", from_bound_team(single_visits, single_sizes, team));

    int nowait_visits[max_team]{};
    int nowait_sizes[max_team]{};
#pragma omp parallel
#pragma omp single nowait
    {
        record_executor(nowait_visits, nowait_sizes);
    }
    checks.check("associated-single-nowait-join",
                 total_visits(nowait_visits) == 1 && from_bound_team(nowait_visits, nowait_sizes, team));

    int primary_visits[max_team]{};
    int primary_sizes[max_team]{};
#pragma omp parallel
#pragma omp masked
    {
        record_executor(primary_visits, primary_sizes);
    }
    checks.check("associated-masked-primary", primary_visits[0] == 1 &&
                 total_visits(primary_visits) == 1 && primary_sizes[0] == team);

    int filtered_visits[max_team]{};
    int filtered_sizes[max_team]{};
#pragma omp parallel
#pragma omp masked filter(1)
    {
        record_executor(filtered_visits, filtered_sizes);
    }
    bool filtered = team == 1 ? total_visits(filtered_visits) == 0
                              : filtered_visits[1] == 1 && total_visits(filtered_visits) == 1 &&
                                filtered_sizes[1] == team;
    checks.check("associated-masked-filter", filtered);

    int for_visits[max_team * slots_per_rank]{};
    int for_sizes[max_team]{};
#pragma omp parallel
#pragma omp for schedule(static, 2)
    for (int index = 2; index < 9; ++index) {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < max_team) {
            ++for_visits[rank * slots_per_rank + index];
            for_sizes[rank] = omp_get_num_threads();
        }
    }

    bool exactly_once = true;
    bool cyclic_owners = true;
    for (int index = 0; index < slots_per_rank; ++index) {
        bool in_range = index >= 2 && index < 9;
        int entered = 0;
        for (int rank = 0; rank < max_team; ++rank) {
            int from_rank = for_visits[rank * slots_per_rank + index];
            int expected = in_range && rank == ((index - 2) / 2) % team ? 1 : 0;
            entered += from_rank;
            cyclic_owners = cyclic_owners && from_rank == expected;
        }
        exactly_once = exactly_once && entered == (in_range ? 1 : 0);
    }

    bool all_workers = true;
    for (int rank = 0; rank < team; ++rank)
        all_workers = all_workers && for_sizes[rank] == team;
    checks.check("associated-for-exact-visits", exactly_once);
    checks.check("associated-for-team", all_workers);
    checks.check("associated-for-static-chunks", cyclic_owners);
    checks.report();
    return checks.passed() ? 0 : 1;
}
