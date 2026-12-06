// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: runtime-static-stride runtime-dynamic-stride runtime-inclusive-tail runtime-empty-range runtime-large-step

#include <omp.h>
#include "../coverage-checks.h"

int static_sum(int first, int bound, int stride) noexcept {
    int sum = 17;
    int i;
#pragma omp parallel for schedule(static, 2) reduction(+:sum)
    for (i = first; i < bound; i += stride) { sum += i; }
    return sum;
}

int dynamic_sum(int first, int bound, int stride) noexcept {
    int sum = -3;
#pragma omp parallel for schedule(dynamic, 2) reduction(+:sum)
    for (int i = first; i <= bound; i += stride) { sum += i; }
    return sum;
}

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(4);
    checks.check("runtime-static-stride", static_sum(-7, 10, 4) == 22);
    checks.check("runtime-dynamic-stride", dynamic_sum(5, 23, 7) == 33);
    checks.check("runtime-inclusive-tail", dynamic_sum(-2, 10, 3) == 17);
    checks.check("runtime-empty-range", static_sum(3, 3, 2) == 17 && dynamic_sum(4, 3, 2) == -3);
    checks.check("runtime-large-step", dynamic_sum(-80000, 100000, 90000) == 29997);
    checks.report();
    return checks.passed() ? 0 : 1;
}
