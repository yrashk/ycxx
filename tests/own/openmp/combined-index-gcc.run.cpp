// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: gcc-shared-index-visits gcc-shared-index-reduction gcc-shared-index-preserved

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int index = 29;
    int total = 4;
    int visits[6] = {};
#pragma omp parallel for schedule(static, 2) shared(index) reduction(+:total)
    for (index = 1; index < 5; ++index) {
        ++visits[index];
        total += index;
    }
    checks.check("gcc-shared-index-visits", visits[0] == 0 && visits[1] == 1 && visits[2] == 1 &&
                                           visits[3] == 1 && visits[4] == 1 && visits[5] == 0);
    checks.check("gcc-shared-index-reduction", total == 14);
    checks.check("gcc-shared-index-preserved", index == 29);
    checks.report();
    return checks.passed() ? 0 : 1;
}
