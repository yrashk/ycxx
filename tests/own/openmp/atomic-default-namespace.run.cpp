// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: atomic-default-namespace-operation atomic-default-explicit-override

#include "../coverage-checks.h"

#define HOST_ORDERS _Pragma("omp requires atomic_default_mem_order(acq_rel)")
namespace requirements {
HOST_ORDERS
}

int main() {
    ycxx_test::Checks<2> checks;
    int value = 3;
#pragma omp atomic update
    value += 19;
    int observed = 0;
#pragma omp atomic read
    observed = value;
#pragma omp atomic write relaxed
    value = 29;
    int explicit_read = 0;
#pragma omp atomic read relaxed
    explicit_read = value;
    checks.check("atomic-default-namespace-operation", observed == 22);
    checks.check("atomic-default-explicit-override", explicit_read == 29);
    checks.report();
    return checks.passed() ? 0 : 1;
}
