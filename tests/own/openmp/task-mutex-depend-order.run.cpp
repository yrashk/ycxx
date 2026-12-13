// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 15
// CHECKS: task-mutex-ready-sibling

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    omp_set_dynamic(0);
    int predecessor = 0;
    int mutex = 0;
    int released = 0;
    int finished = 0;

#pragma omp parallel num_threads(2)
#pragma omp single
    {
        if (omp_get_num_threads() == 1) {
            finished = 1;
        } else {
#pragma omp task depend(out: predecessor) shared(released)
            {
                int ready = 0;
                while (!ready) {
#pragma omp atomic read
                    ready = released;
#pragma omp taskyield
                }
            }
#pragma omp task depend(in: predecessor) depend(mutexinoutset: mutex) shared(finished)
            { finished = 1; }
#pragma omp task depend(mutexinoutset: mutex) shared(released)
            {
                // This sibling can run before the earlier task blocked on predecessor.
#pragma omp atomic write
                released = 1;
            }
#pragma omp taskwait
        }
    }

    checks.check("task-mutex-ready-sibling", finished == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
