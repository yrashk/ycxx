// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: parallel-for-order-concurrent for-order-reproducible for-order-unconstrained

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int combined[17]{};
    int workshare[17]{};
    int unconstrained_sum = 7;

#pragma omp parallel for order(concurrent) schedule(static, 3) shared(combined)
    for (int i = 0; i < 17; ++i) {
        combined[i] = 2 * i + 11;
    }
#pragma omp parallel
    {
#pragma omp for order(reproducible: concurrent)
        for (int i = 0; i < 17; ++i) {
            workshare[i] = combined[i] - i;
        }
    }
#pragma omp parallel for order(unconstrained: concurrent) reduction(+: unconstrained_sum)
    for (int i = 0; i < 17; ++i) {
        unconstrained_sum += i;
    }

    bool combined_ok = true;
    bool workshare_ok = true;
    for (int i = 0; i < 17; ++i) {
        combined_ok = combined_ok && combined[i] == 2 * i + 11;
        workshare_ok = workshare_ok && workshare[i] == i + 11;
    }
    checks.check("parallel-for-order-concurrent", combined_ok);
    checks.check("for-order-reproducible", workshare_ok);
    checks.check("for-order-unconstrained", unconstrained_sum == 143);
    checks.report();
    return checks.passed() ? 0 : 1;
}
