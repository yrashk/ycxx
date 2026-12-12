// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: split-clause-private-storage split-clause-original-preserved split-clause-values

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_num_threads(1);
    int temp = 67;
    int* original = &temp;
    bool separate[3] = {};
    int values[3] = {};
    // On this compound directive, shared applies to parallel and private to for.
#pragma omp parallel for schedule(static) shared(temp) private(temp)
    for (int i = 0; i < 3; ++i) {
        temp = 19 + i;
        separate[i] = &temp != original;
        values[i] = temp;
    }
    checks.check("split-clause-private-storage", separate[0] && separate[1] && separate[2]);
    checks.check("split-clause-original-preserved", temp == 67);
    checks.check("split-clause-values", values[0] == 19 && values[1] == 20 && values[2] == 21);
    checks.report();
    return checks.passed() ? 0 : 1;
}
