// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: contiguous-visits contiguous-reduction contiguous-index-preserved contiguous-team
// CHECKS: cyclic-visits cyclic-owners cyclic-reduction cyclic-index-preserved

#include <omp.h>
#include "../coverage-checks.h"

constexpr int visit_slots = 12;

bool exact_visits(const int* visits, int first, int end) {
    for (int i = 0; i < visit_slots; ++i) {
        if (visits[i] != (i >= first && i < end ? 1 : 0))
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int contiguous_index = 71;
    int contiguous_bound = 8;
    int contiguous_total = 13;
    int contiguous_visits[visit_slots] = {};
    bool contiguous_contexts[visit_slots] = {};
#pragma omp parallel for schedule(static) reduction(+:contiguous_total)
    for (contiguous_index = 2; contiguous_index < contiguous_bound; ++contiguous_index) {
        ++contiguous_visits[contiguous_index];
        contiguous_total += contiguous_index;
        contiguous_contexts[contiguous_index] = omp_get_num_threads() == team && omp_get_level() == 1;
    }
    bool contiguous_team = true;
    for (int i = 2; i < contiguous_bound; ++i)
        contiguous_team = contiguous_team && contiguous_contexts[i];
    checks.check("contiguous-visits", exact_visits(contiguous_visits, 2, contiguous_bound));
    checks.check("contiguous-reduction", contiguous_total == 40);
    checks.check("contiguous-index-preserved", contiguous_index == 71);
    checks.check("contiguous-team", contiguous_team);

    int cyclic_index = 91;
    int cyclic_total = 17;
    int cyclic_visits[visit_slots] = {};
    int cyclic_owners[visit_slots] = {};
#pragma omp parallel for schedule(static, 2) reduction(+:cyclic_total)
    for (cyclic_index = 3; cyclic_index <= 9; cyclic_index++) {
        ++cyclic_visits[cyclic_index];
        cyclic_total += cyclic_index;
        cyclic_owners[cyclic_index] = omp_get_num_threads() == team && omp_get_level() == 1 ?
                                      omp_get_thread_num() + 1 : -1;
    }
    bool owners_match = true;
    for (int i = 0; i < visit_slots; ++i) {
        int expected = i >= 3 && i <= 9 ? ((i - 3) / 2) % team + 1 : 0;
        owners_match = owners_match && cyclic_owners[i] == expected;
    }
    checks.check("cyclic-visits", exact_visits(cyclic_visits, 3, 10));
    checks.check("cyclic-owners", owners_match);
    checks.check("cyclic-reduction", cyclic_total == 59);
    checks.check("cyclic-index-preserved", cyclic_index == 91);
    checks.report();
    return checks.passed() ? 0 : 1;
}
