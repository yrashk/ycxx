#include <omp.h>
#include "../coverage-checks.h"

void count_atomic_visits(int& combined, int& workshare) {
#pragma omp parallel for order(concurrent)
    for (int i = 0; i < 9; ++i) {
#pragma omp atomic update //! error
        ++combined;
    }
#pragma omp parallel
    {
#pragma omp for order(concurrent)
        for (int i = 0; i < 9; ++i) {
#pragma omp atomic update //! error
            ++workshare;
        }
    }
}

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int combined = 0;
    int workshare = 0;
    count_atomic_visits(combined, workshare);
    checks.check("order-concurrent-combined-atomic", combined == 9);
    checks.check("order-concurrent-workshare-atomic", workshare == 9);
    checks.report();
    return checks.passed() ? 0 : 1;
}
