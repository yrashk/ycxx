#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int exclusive_index = -73;
    int inclusive_index = 46;
    int visits[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
#pragma omp for schedule(static) lastprivate(exclusive_index)
        for (exclusive_index = 7; exclusive_index < 4; ++exclusive_index) {
            if (rank >= 0 && rank < 2)
                ++visits[rank];
        }

#pragma omp for schedule(static, 2) nowait lastprivate(inclusive_index)
        for (inclusive_index = 9; inclusive_index <= 4; ++inclusive_index) {
            if (rank >= 0 && rank < 2)
                ++visits[rank];
        }
    }
    checks.check("empty-index-no-visits", visits[0] == 0 && visits[1] == 0);
    checks.check("empty-index-exclusive", exclusive_index == expected_exclusive);
    checks.check("empty-index-inclusive", inclusive_index == expected_inclusive);
    checks.report();
    return checks.passed() ? 0 : 1;
}
