// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskgroup-reduction-outer taskgroup-reduction-inner taskgroup-reduction-serial

#include <omp.h>
#include "../coverage-checks.h"

void add_through_reference(int& item, int contribution) {
#pragma omp task in_reduction(+: item) firstprivate(contribution)
    item += contribution;
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int outer = 10;
    int inner = 20;
    int inner_visible = -1;
    int outer_visible = -1;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskgroup task_reduction(+: outer)
        {
#pragma omp task in_reduction(+: outer)
            {
                outer += 2;
#pragma omp task in_reduction(+: outer)
                outer += 5;
#pragma omp taskwait
            }
#pragma omp taskgroup task_reduction(+: inner)
            {
                add_through_reference(outer, 3);
                add_through_reference(inner, 4);
#pragma omp taskloop in_reduction(+: inner) nogroup grainsize(2)
                for (int i = 1; i <= 4; ++i) inner += i;
            }
            inner_visible = inner;
        }
        outer_visible = outer;
    }
    checks.check("taskgroup-reduction-outer", outer_visible == 20);
    checks.check("taskgroup-reduction-inner", inner_visible == 34);

    int serial = 7;
#pragma omp taskgroup task_reduction(+: serial)
    {
        add_through_reference(serial, 8);
#pragma omp taskloop in_reduction(+: serial) num_tasks(2)
        for (int i = 1; i <= 3; ++i) serial += i;
    }
    checks.check("taskgroup-reduction-serial", serial == 21);
    checks.report();
    return checks.passed() ? 0 : 1;
}
