// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: order-concurrent-combined-runtime-call order-concurrent-workshare-runtime-call

#include "../coverage-checks.h"
#include "for-order-runtime-call.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);
    int combined[4]{};
    int workshare[4]{};
    query_levels(combined, workshare);
    bool combined_ok = true;
    bool workshare_ok = true;
    for (int i = 0; i < 4; ++i) {
        combined_ok = combined_ok && combined[i] == 1;
        workshare_ok = workshare_ok && workshare[i] == 1;
    }
    checks.check("order-concurrent-combined-runtime-call", combined_ok);
    checks.check("order-concurrent-workshare-runtime-call", workshare_ok);
    checks.report();
    return checks.passed() ? 0 : 1;
}
