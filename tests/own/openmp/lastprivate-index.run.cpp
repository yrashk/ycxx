// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: contiguous-index-visits contiguous-index-copyback cyclic-index-ownership cyclic-index-copyback

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int contiguous_index = -77;
    int cyclic_index = 51;
    int contiguous_visits[24]{};
    int cyclic_visits[24]{};
    int after_contiguous[2]{};
    int after_cyclic[2]{};
#pragma omp parallel shared(contiguous_index)
    {
        int rank = omp_get_thread_num();
#pragma omp for schedule(static) lastprivate(contiguous_index)
        for (contiguous_index = 3; contiguous_index < 9; ++contiguous_index) {
            if (rank >= 0 && rank < 2)
                ++contiguous_visits[rank * 12 + contiguous_index];
        }
        if (rank >= 0 && rank < 2)
            after_contiguous[rank] = contiguous_index;

#pragma omp for lastprivate(cyclic_index) schedule(static, 2) nowait
        for (cyclic_index = 4; cyclic_index <= 10; cyclic_index++) {
            if (rank >= 0 && rank < 2)
                ++cyclic_visits[rank * 12 + cyclic_index];
        }
#pragma omp barrier
        if (rank >= 0 && rank < 2)
            after_cyclic[rank] = cyclic_index;
    }

    bool contiguous_exactly_once = true;
    bool cyclic_owners_correct = true;
    for (int i = 0; i < 12; ++i) {
        int contiguous_expected = i >= 3 && i < 9 ? 1 : 0;
        contiguous_exactly_once = contiguous_exactly_once &&
                                  contiguous_visits[i] + contiguous_visits[12 + i] == contiguous_expected;
        for (int rank = 0; rank < 2; ++rank) {
            int cyclic_expected = i >= 4 && i <= 10 && rank == ((i - 4) / 2) % team ? 1 : 0;
            cyclic_owners_correct = cyclic_owners_correct && cyclic_visits[rank * 12 + i] == cyclic_expected;
        }
    }
    checks.check("contiguous-index-visits", contiguous_exactly_once);
    checks.check("contiguous-index-copyback",
                 contiguous_index == 9 && after_contiguous[0] == 9 && after_contiguous[team - 1] == 9);
    checks.check("cyclic-index-ownership", cyclic_owners_correct);
    checks.check("cyclic-index-copyback",
                 cyclic_index == 11 && after_cyclic[0] == 11 && after_cyclic[team - 1] == 11);
    checks.report();
    return checks.passed() ? 0 : 1;
}
