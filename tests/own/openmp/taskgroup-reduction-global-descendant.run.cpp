// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-reduction-global-joined-descendants

#include "../coverage-checks.h"

int sum = 7;

void add_through_global(int contribution) {
#pragma omp task in_reduction(+: sum) firstprivate(contribution)
    sum += contribution;
}

int main() {
    ycxx_test::Checks<1> checks;
#pragma omp taskloop reduction(+: sum) num_tasks(2)
    for (int i = 1; i <= 3; ++i) {
        add_through_global(i);
        sum += 2 * i;
    }
    checks.check("taskloop-reduction-global-joined-descendants", sum == 25);
    checks.report();
    return checks.passed() ? 0 : 1;
}
