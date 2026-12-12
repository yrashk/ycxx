// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: unnamed-none-hint

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    int observed = 11;
#pragma omp critical hint(omp_sync_hint_none)
    {
        observed += 7;
    }
    checks.check("unnamed-none-hint", observed == 18);
    checks.report();
    return checks.passed() ? 0 : 1;
}
