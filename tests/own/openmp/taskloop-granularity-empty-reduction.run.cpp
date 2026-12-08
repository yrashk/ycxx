// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: taskloop-grain-empty-reduction

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    int sum = 19;
#pragma omp parallel num_threads(2)
#pragma omp single
    {
#pragma omp taskloop grainsize(strict: 2) reduction(+: sum)
        for (int i = 3; i < 2; ++i) {
            sum += i;
        }
    }
    checks.check("taskloop-grain-empty-reduction", sum == 19);
    checks.report();
    return checks.passed() ? 0 : 1;
}
