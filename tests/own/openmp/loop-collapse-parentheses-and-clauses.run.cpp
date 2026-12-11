// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: collapse-parenthesized-condition collapse-separate-lastprivate-visits collapse-separate-lastprivate-indices

#include <omp.h>
#include "../coverage-checks.h"

bool exactly_once(const int* visits, int count) noexcept {
    for (int i = 0; i < count; ++i) {
        if (visits[i] != 1)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    omp_set_num_threads(limit < 4 ? limit : 4);

    int linear_visits[4]{};
    int rectangular_visits[15]{};
    int x = -81;
    int y = -92;
#pragma omp parallel
    {
#pragma omp loop collapse(1)
        for (int x = 0; ((x < 4)); ++x)
            ++linear_visits[x];

#pragma omp loop collapse(2) lastprivate(x) lastprivate(y)
        for (x = -3; x < 2; ++x) {
            for (y = 4; y <= 6; ++y)
                ++rectangular_visits[3 * (x + 3) + y - 4];
        }
    }

    checks.check("collapse-parenthesized-condition", exactly_once(linear_visits, 4));
    checks.check("collapse-separate-lastprivate-visits", exactly_once(rectangular_visits, 15));
    checks.check("collapse-separate-lastprivate-indices", x == 2 && y == 7);
    checks.report();
    return checks.passed() ? 0 : 1;
}
