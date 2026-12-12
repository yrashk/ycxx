// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: explicit-shared-reference-total explicit-shared-reference-binding

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    int total = 17;
    int& item = total;
    bool restored[2]{};
#pragma omp parallel shared(item)
    {
        int rank = omp_get_thread_num();
#pragma omp for schedule(static) reduction(original(shared), +:item)
        for (int i = 0; i < 6; ++i)
            item += i + 2;
        if (rank >= 0 && rank < 2)
            restored[rank] = &item == &total && item == 44;
    }
    checks.check("explicit-shared-reference-total", total == 44);
    checks.check("explicit-shared-reference-binding", restored[0] && restored[team - 1]);
    checks.report();
    return checks.passed() ? 0 : 1;
}
