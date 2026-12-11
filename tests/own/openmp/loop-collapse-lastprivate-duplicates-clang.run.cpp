// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: collapse-clang-duplicate-lastprivate-item collapse-clang-duplicate-lastprivate-clause

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    omp_set_num_threads(limit < 4 ? limit : 4);

    int item_x = -61;
    int item_y = -73;
    int clause_x = -62;
    int clause_y = -74;
    int item_visits[15]{};
    int clause_visits[15]{};
#pragma omp parallel
    {
#pragma omp loop collapse(2) lastprivate(item_x, item_x)
        for (item_x = -3; item_x < 2; ++item_x) {
            for (item_y = 4; item_y <= 6; ++item_y)
                ++item_visits[3 * (item_x + 3) + item_y - 4];
        }

#pragma omp loop collapse(2) lastprivate(clause_x) lastprivate(clause_x)
        for (clause_x = -3; clause_x < 2; ++clause_x) {
            for (clause_y = 4; clause_y <= 6; ++clause_y)
                ++clause_visits[3 * (clause_x + 3) + clause_y - 4];
        }
    }

    bool item_once = true;
    bool clause_once = true;
    for (int i = 0; i < 15; ++i) {
        item_once = item_once && item_visits[i] == 1;
        clause_once = clause_once && clause_visits[i] == 1;
    }
    checks.check("collapse-clang-duplicate-lastprivate-item", item_once && item_x == 2 && item_y == -73);
    checks.check("collapse-clang-duplicate-lastprivate-clause", clause_once && clause_x == 2 && clause_y == -74);
    checks.report();
    return checks.passed() ? 0 : 1;
}
