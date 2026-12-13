// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: task-affinity-array-section task-affinity-writer-reader task-affinity-data

#include <omp.h>
#include "../coverage-checks.h"

void generate(int* data, int length, int& observed) {
    int ready = 0;
#pragma omp task shared(ready) depend(out:ready) affinity(data[0:length], ready)
    {
        for (int i = 0; i < length; ++i) data[i] = 3 * i;
        ready = 12;
    }
#pragma omp task shared(ready, observed) depend(in:ready) affinity(data[1])
    {
        observed = ready + data[length - 1];
        data[1] += 100;
    }
#pragma omp taskwait
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    int values[8]{};
    int observed = 0;
#pragma omp parallel num_threads(2)
#pragma omp single
    { generate(values, 8, observed); }
    checks.check("task-affinity-array-section", values[0] == 0 && values[7] == 21);
    checks.check("task-affinity-writer-reader", observed == 33);
    checks.check("task-affinity-data", values[1] == 103 && values[2] == 6);
    checks.report();
    return checks.passed() ? 0 : 1;
}
