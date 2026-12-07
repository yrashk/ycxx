// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: critical-team unnamed-exclusion same-name-exclusion differently-named-nesting named-hint-body

#include <omp.h>
#include "../coverage-checks.h"

constexpr int rounds = 8192;

void unnamed_one(int& value) noexcept {
#pragma omp critical
    {
        value += 1;
    }
}

void unnamed_two(int& value) noexcept {
#pragma omp critical
    {
        value += 2;
    }
}

void named_three(int& value) noexcept {
#pragma omp critical(critical_fixture_counter) hint(omp_sync_hint_contended | omp_sync_hint_nonspeculative)
    {
        value += 3;
    }
}

void named_five(int& value) noexcept {
#pragma omp critical(critical_fixture_counter) hint(omp_sync_hint_contended | omp_sync_hint_nonspeculative)
    {
        value += 5;
    }
}

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int unnamed = 17;
    int named = 19;
    int nested = 7;
    bool context[2] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < team)
            context[rank] = omp_get_num_threads() == team && omp_get_level() == 1;
#pragma omp barrier
        for (int i = 0; i < rounds; ++i) {
            if (rank == 0) {
                unnamed_one(unnamed);
                named_three(named);
            } else {
                unnamed_two(unnamed);
                named_five(named);
            }
        }
#pragma omp critical(critical_fixture_outer)
        {
#pragma omp critical(critical_fixture_inner)
            {
                ++nested;
            }
        }
    }
    checks.check("critical-team", context[0] && context[team - 1]);
    checks.check("unnamed-exclusion", unnamed == 17 + (team == 2 ? 3 : 1) * rounds);
    checks.check("same-name-exclusion", named == 19 + (team == 2 ? 8 : 3) * rounds);
    checks.check("differently-named-nesting", nested == 7 + team);

    int hinted = 0;
#pragma omp critical(critical_fixture_hint) hint(omp_sync_hint_uncontended + omp_sync_hint_nonspeculative)
    {
        hinted = 31;
    }
    checks.check("named-hint-body", hinted == 31);
    checks.report();
    return checks.passed() ? 0 : 1;
}
