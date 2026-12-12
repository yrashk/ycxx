// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-explicit-firstprivate-bound taskloop-parenthesized-condition taskloop-implicit-firstprivate-bound

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int n = 4;
    int total = 0;
    int first_seen = -1;
#pragma omp taskloop firstprivate(n) shared(total, first_seen) num_tasks(1)
    for (int index = 0; index < n; ++index) {
        if (index == 0)
            first_seen = n;
        n = 0;
        ++total;
    }
    checks.check("taskloop-explicit-firstprivate-bound", total == 4 && n == 4 && first_seen == 4);

    int visits[3]{};
    bool parenthesized = false;
    bool implicit_copy = false;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop num_tasks(2) shared(visits)
        for (int i = 0; (i < 3); ++i)
            ++visits[i];
        parenthesized = visits[0] == 1 && visits[1] == 1 && visits[2] == 1;

        int extent = 5;
        int count = 0;
        int initial_extent = -1;
#pragma omp taskloop num_tasks(1) shared(count, initial_extent)
        for (int index = 1; index < extent; ++index) {
            if (index == 1)
                initial_extent = extent;
            extent = 0;
            ++count;
        }
        implicit_copy = count == 4 && extent == 5 && initial_extent == 5;
    }
    checks.check("taskloop-parenthesized-condition", parenthesized);
    checks.check("taskloop-implicit-firstprivate-bound", implicit_copy);
    checks.report();
    return checks.passed() ? 0 : 1;
}
