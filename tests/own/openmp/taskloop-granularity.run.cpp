// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-strict-grain-tail taskloop-default-grain-bounds taskloop-strict-count-balance taskloop-count-capped taskloop-grain-empty

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int counter = 0;
    int strict_grain[11]{};
    int relaxed_grain[11]{};
    int strict_count[11]{};
    int capped_count[3]{};
    int untouched = 19;
#pragma omp parallel
#pragma omp single
    {
#pragma omp taskloop grainsize(strict: 4) firstprivate(counter)
        for (int i = 0; i < 11; ++i) {
            strict_grain[i] = ++counter;
        }
#pragma omp taskloop grainsize(3) firstprivate(counter)
        for (int i = 0; i < 11; ++i) {
            relaxed_grain[i] = ++counter;
        }
#pragma omp taskloop num_tasks(strict: 3) firstprivate(counter)
        for (int i = 0; i < 11; ++i) {
            strict_count[i] = ++counter;
        }
#pragma omp taskloop num_tasks(strict: 20) firstprivate(counter)
        for (int i = 0; i < 3; ++i) {
            capped_count[i] = ++counter;
        }
#pragma omp taskloop grainsize(strict: 2)
        for (int i = 2; i < 2; ++i) {
            untouched += i;
        }
    }

    bool grain_ok = true;
    bool count_ok = true;
    bool relaxed_ok = relaxed_grain[0] == 1;
    for (int i = 0; i < 11; ++i) {
        const int expected = i % 4 + 1;
        grain_ok = grain_ok && strict_grain[i] == expected;
        count_ok = count_ok && strict_count[i] == expected;
        if (i != 0) {
            const int previous = relaxed_grain[i - 1];
            const int current = relaxed_grain[i];
            if (current == 1) relaxed_ok = relaxed_ok && previous >= 3 && previous < 6;
            else relaxed_ok = relaxed_ok && current == previous + 1 && current < 6;
        }
    }
    checks.check("taskloop-strict-grain-tail", grain_ok);
    checks.check("taskloop-default-grain-bounds", relaxed_ok);
    checks.check("taskloop-strict-count-balance", count_ok);
    checks.check("taskloop-count-capped", capped_count[0] == 1 && capped_count[1] == 1 && capped_count[2] == 1);
    checks.check("taskloop-grain-empty", untouched == 19);
    checks.report();
    return checks.passed() ? 0 : 1;
}
