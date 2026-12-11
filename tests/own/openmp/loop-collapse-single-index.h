#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    omp_set_num_threads(limit < 4 ? limit : 4);

    int outer_only_x = -41;
    int outer_only_y = -53;
    int inner_only_x = -41;
    int inner_only_y = -53;
    int outer_visits[6]{};
    int inner_visits[6]{};
#pragma omp parallel
    {
#pragma omp loop collapse(2) lastprivate(outer_only_x)
        for (outer_only_x = 1; outer_only_x <= 2; ++outer_only_x) {
            for (outer_only_y = -4; outer_only_y < -1; ++outer_only_y)
                ++outer_visits[3 * (outer_only_x - 1) + outer_only_y + 4];
        }

#pragma omp loop collapse(2) lastprivate(inner_only_y)
        for (inner_only_x = 1; inner_only_x <= 2; ++inner_only_x) {
            for (inner_only_y = -4; inner_only_y < -1; ++inner_only_y)
                ++inner_visits[3 * (inner_only_x - 1) + inner_only_y + 4];
        }
    }

    bool exactly_once = true;
    for (int point = 0; point < 6; ++point)
        exactly_once = exactly_once && outer_visits[point] == 1 && inner_visits[point] == 1;
    checks.check("collapse-single-list-visits", exactly_once);
    checks.check("collapse-outer-only-listed-index", outer_only_x == 3);
    checks.check("collapse-outer-only-unlisted-index", outer_only_y == (copy_both_indices ? -1 : -53));
    checks.check("collapse-inner-only-listed-index", inner_only_y == -1);
    checks.check("collapse-inner-only-unlisted-index", inner_only_x == (copy_both_indices ? 3 : -41));
    checks.report();
    return checks.passed() ? 0 : 1;
}
