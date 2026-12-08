// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskgroup-reduction-global-identity taskloop-reduction-global-helper taskgroup-reduction-other-global

#include <omp.h>
#include "../coverage-checks.h"

int sum = 7;
static int other = 5;

void add_through_global(int contribution) {
#pragma omp task in_reduction(+: sum) firstprivate(contribution)
    sum += contribution;
#pragma omp taskwait
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskgroup task_reduction(+: sum)
        {
#pragma omp task in_reduction(+: sum)
            {
                int* private_address = &sum;
                *private_address += 3;
#pragma omp task in_reduction(+: sum)
                sum += 4;
#pragma omp taskwait
            }
#pragma omp taskgroup task_reduction(+: other)
            {
                add_through_global(8);
#pragma omp taskloop in_reduction(+: sum) nogroup num_tasks(2)
                for (int i = 1; i <= 3; ++i) sum += i;
#pragma omp task in_reduction(+: other)
                other += 9;
            }
        }
    }
    checks.check("taskgroup-reduction-global-identity", sum == 28);
    checks.check("taskgroup-reduction-other-global", other == 14);

#pragma omp taskloop reduction(+: sum) num_tasks(2)
    for (int i = 1; i <= 3; ++i) {
        add_through_global(i);
        sum += 2 * i;
    }
    checks.check("taskloop-reduction-global-helper", sum == 46);
    checks.report();
    return checks.passed() ? 0 : 1;
}
