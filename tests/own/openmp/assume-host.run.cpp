// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: assume-disabled-parallel assume-true-sequence assume-runtime-inquiry assume-implicit-assumption

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    int values[8]{};

#pragma omp assume no_openmp_constructs(false)
    {
#pragma omp parallel for num_threads(2)
        for (int i = 0; i < 8; ++i) values[i] = i + 1;
    }
    bool visited = true;
    for (int i = 0; i < 8; ++i) visited = visited && values[i] == i + 1;
    checks.check("assume-disabled-parallel", visited);

    int total = 0;
#pragma omp assume no_openmp_constructs(true) no_openmp_routines
    for (int i = 0; i < 8; ++i) total += 2 * values[i];
    checks.check("assume-true-sequence", total == 72);

    int initial_thread = 0;
#pragma omp assume no_openmp_constructs(1)
    initial_thread = omp_in_parallel() == 0;
    checks.check("assume-runtime-inquiry", initial_thread == 1);

#pragma omp assume no_openmp no_parallelism
    {
        total += values[7];
    }
    checks.check("assume-implicit-assumption", total == 80);
    checks.report();
    return checks.passed() ? 0 : 1;
}
