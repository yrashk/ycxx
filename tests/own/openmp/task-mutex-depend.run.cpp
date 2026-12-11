// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-mutex-writer-reader task-mutex-exclusion task-mutex-aliases task-mutex-included

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    int guard = 0;
    int active = 0;
    int overlaps = 0;
    int value = 0;
    int result = 0;
    int included = 0;
    int& alias = guard;

#pragma omp parallel num_threads(2)
#pragma omp single
    {
#pragma omp task depend(out: guard)
        { value = 7; }

        for (int i = 0; i < 16; ++i) {
#pragma omp task depend(mutexinoutset: alias) shared(active, overlaps, value)
            {
#pragma omp atomic update
                ++active;
#pragma omp taskyield
                int simultaneous;
#pragma omp atomic read
                simultaneous = active;
                if (simultaneous != 1) {
#pragma omp atomic update
                    ++overlaps;
                }
                value += 2;
#pragma omp atomic update
                --active;
            }
        }

#pragma omp task if(0) depend(mutexinoutset: guard)
        { included = 1; value += 3; }

#pragma omp task depend(in: guard)
        { result = value; }
    }

    checks.check("task-mutex-writer-reader", result == 42);
    checks.check("task-mutex-exclusion", overlaps == 0 && active == 0);
    checks.check("task-mutex-aliases", value == result && &alias == &guard);
    checks.check("task-mutex-included", included == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
