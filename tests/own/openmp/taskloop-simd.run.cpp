// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskloop-simd-atomic-reduction taskloop-simd-shared-visits parallel-masked-taskloop-simd

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    int sum = 5;
    int visits[8]{};
    int count = 0;
#pragma omp parallel num_threads(2)
#pragma omp single
    {
#pragma omp taskloop simd reduction(+: sum) grainsize(3) shared(visits)
        for (int i = 0; i < 8; ++i) {
#pragma omp atomic update
            sum += i;
            visits[i] += 1;
        }
#pragma omp taskloop simd reduction(+: sum)
        for (int i = 1; i < 1; ++i) sum += i;
    }
    checks.check("taskloop-simd-atomic-reduction", sum == 33);
    bool visited = true;
    for (int i = 0; i < 8; ++i) visited = visited && visits[i] == 1;
    checks.check("taskloop-simd-shared-visits", visited);
#pragma omp parallel masked taskloop simd num_threads(2) num_tasks(3) shared(visits, count)
    for (int i = 0; i < 8; ++i) {
        visits[i] += 2 * i;
#pragma omp atomic update
        ++count;
    }
    bool completed = count == 8;
    for (int i = 0; i < 8; ++i) completed = completed && visits[i] == 1 + 2 * i;
    checks.check("parallel-masked-taskloop-simd", completed);
    checks.report();
    return checks.passed() ? 0 : 1;
}
