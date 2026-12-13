// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: loop-product-with-original loop-all-positive-min loop-all-negative-max loop-empty-reductions-preserve-originals loop-reduction-complete-before-resume

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    int factors[5]{-2, 3, -1, 2, 1};
    int product = 2;
    int minimum = 33;
    int maximum = -50;
    int empty_product = -19;
    int empty_min = 13;
    int empty_max = -21;
    int empty_bound = 0;
    bool visible[3]{};
#pragma omp parallel
    {
#pragma omp loop bind(parallel) reduction(*:product)
        for (int index = 0; index < 5; ++index)
            product *= factors[index];
        bool complete = product == 24;

#pragma omp loop bind(parallel) order(concurrent) reduction(min:minimum)
        for (int index = 2; index < 8; ++index) {
            int candidate = 4 * index + 3;
            if (candidate < minimum)
                minimum = candidate;
        }
        complete = (minimum == 11) && complete;

#pragma omp loop bind(parallel) reduction(max:maximum)
        for (int index = 2; index < 8; ++index) {
            int candidate = -26 + 3 * index;
            if (candidate > maximum)
                maximum = candidate;
        }
        complete = (maximum == -5) && complete;

#pragma omp loop bind(parallel) reduction(*:empty_product)
        for (int index = 0; index < empty_bound; ++index)
            empty_product *= index + 3;
        complete = (empty_product == -19) && complete;

#pragma omp loop bind(parallel) reduction(min:empty_min)
        for (int index = 0; index < empty_bound; ++index) {
            if (index < empty_min)
                empty_min = index;
        }
        complete = (empty_min == 13) && complete;

#pragma omp loop bind(parallel) reduction(max:empty_max)
        for (int index = 0; index < empty_bound; ++index) {
            if (index > empty_max)
                empty_max = index;
        }
        complete = (empty_max == -21) && complete;

        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3)
            visible[rank] = complete && omp_get_num_threads() == team;
    }

    bool all_visible = true;
    for (int rank = 0; rank < team; ++rank)
        all_visible = all_visible && visible[rank];
    checks.check("loop-product-with-original", product == 24);
    checks.check("loop-all-positive-min", minimum == 11);
    checks.check("loop-all-negative-max", maximum == -5);
    checks.check("loop-empty-reductions-preserve-originals", empty_product == -19 && empty_min == 13 && empty_max == -21);
    checks.check("loop-reduction-complete-before-resume", all_visible);
    checks.report();
    return checks.passed() ? 0 : 1;
}
