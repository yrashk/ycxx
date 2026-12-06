// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: combined-worksharing-visits combined-masked-iterations standalone-worksharing-visits standalone-masked-iterations

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slots = 8;

bool exact_worksharing_visits(const int* visits, int bound) {
    for (int i = 0; i < slots; ++i) {
        if (visits[i] != (i < bound ? 1 : 0))
            return false;
    }
    return true;
}

bool exact_masked_iterations(const int* markers, int bound, int team, int selected) {
    for (int i = 0; i < slots; ++i) {
        int expected = i < bound && i % team == selected ? 10 + selected : 0;
        if (markers[i] != expected)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bound = 7;
    int combined_visits[slots] = {};
    int combined_markers[slots] = {};
#pragma omp parallel for schedule(static, 1)
    for (int i = 0; i < bound; ++i) {
        ++combined_visits[i];
#pragma omp masked filter(0)
        {
            combined_markers[i] = omp_get_level() == 1 ? 10 + omp_get_thread_num() : -1;
        }
    }
    checks.check("combined-worksharing-visits", exact_worksharing_visits(combined_visits, bound));
    checks.check("combined-masked-iterations", exact_masked_iterations(combined_markers, bound, team, 0));

    int standalone_visits[slots] = {};
    int standalone_markers[slots] = {};
#pragma omp parallel
    {
#pragma omp for schedule(static, 1)
        for (int i = 0; i < bound; ++i) {
            ++standalone_visits[i];
#pragma omp masked filter(1)
            {
                standalone_markers[i] = omp_get_level() == 1 ? 10 + omp_get_thread_num() : -1;
            }
        }
    }
    checks.check("standalone-worksharing-visits", exact_worksharing_visits(standalone_visits, bound));
    checks.check("standalone-masked-iterations", exact_masked_iterations(standalone_markers, bound, team, 1));
    checks.report();
    return checks.passed() ? 0 : 1;
}
