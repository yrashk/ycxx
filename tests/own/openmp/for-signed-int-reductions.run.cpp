// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: for-product-private-identity for-min-private-identity for-max-private-identity for-singleton-reduction-results for-original-extrema-retained for-reduction-complete-before-resume

#include <limits.h>
#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    int product = -7;
    int minimum = 31;
    int maximum = -45;
    int product_identity = -13;
    int min_identity = 0;
    int max_identity = 0;
    int retained_min = 3;
    int retained_max = -2;
    bool visible[3]{};
#pragma omp parallel
    {
#pragma omp for schedule(static, 1) reduction(*:product)
        for (int index = 4; index < 5; ++index) {
            product_identity = product;
            product *= index + 2;
        }
        bool complete = product == -42;

#pragma omp for schedule(static, 1) reduction(min:minimum)
        for (int index = 4; index < 5; ++index) {
            min_identity = minimum;
            int candidate = index + 5;
            if (candidate < minimum)
                minimum = candidate;
        }
        complete = (minimum == 9) && complete;

#pragma omp for schedule(static, 1) reduction(max:maximum)
        for (int index = 4; index < 5; ++index) {
            max_identity = maximum;
            int candidate = -index - 3;
            if (candidate > maximum)
                maximum = candidate;
        }
        complete = (maximum == -7) && complete;

#pragma omp for schedule(static) reduction(min:retained_min)
        for (int index = 1; index < 6; ++index) {
            int candidate = 3 * index + 7;
            if (candidate < retained_min)
                retained_min = candidate;
        }
        complete = (retained_min == 3) && complete;

#pragma omp for schedule(static) reduction(max:retained_max)
        for (int index = 1; index < 6; ++index) {
            int candidate = -2 * index - 4;
            if (candidate > retained_max)
                retained_max = candidate;
        }
        complete = (retained_max == -2) && complete;

        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3)
            visible[rank] = complete && omp_get_num_threads() == team;
    }

    bool all_visible = true;
    for (int rank = 0; rank < team; ++rank)
        all_visible = all_visible && visible[rank];
    checks.check("for-product-private-identity", product_identity == 1);
    checks.check("for-min-private-identity", min_identity == INT_MAX);
    checks.check("for-max-private-identity", max_identity == INT_MIN);
    checks.check("for-singleton-reduction-results", product == -42 && minimum == 9 && maximum == -7);
    checks.check("for-original-extrema-retained", retained_min == 3 && retained_max == -2);
    checks.check("for-reduction-complete-before-resume", all_visible);
    checks.report();
    return checks.passed() ? 0 : 1;
}
