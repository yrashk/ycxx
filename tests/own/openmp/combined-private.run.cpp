// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: contiguous-visits-and-values contiguous-private-storage contiguous-originals-preserved
// CHECKS: cyclic-visits-and-values cyclic-ranks cyclic-private-storage cyclic-originals-preserved separate-reduction-total

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slots = 10;

bool records_match(const int* visits, const int* values, int first, int end, int base, int step) {
    for (int i = 0; i < slots; ++i) {
        bool visited = i >= first && i < end;
        if (visits[i] != (visited ? 1 : 0) || values[i] != (visited ? base + step * i : 0))
            return false;
    }
    return true;
}

bool addresses_match(const bool* separate, int first, int end) {
    for (int i = first; i < end; ++i) {
        if (!separate[i])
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

    int contiguous_index = 77;
    int contiguous_temp = 88;
    int* original_contiguous_index = &contiguous_index;
    int* original_contiguous_temp = &contiguous_temp;
    int bound = 8;
    int contiguous_visits[slots] = {};
    int contiguous_values[slots] = {};
    bool contiguous_separate[slots] = {};
#pragma omp parallel for schedule(static) private(contiguous_index, contiguous_temp)
    for (contiguous_index = 2; contiguous_index < bound; ++contiguous_index) {
        contiguous_temp = 100 + 3 * contiguous_index;
        ++contiguous_visits[contiguous_index];
        contiguous_values[contiguous_index] = contiguous_temp;
        contiguous_separate[contiguous_index] = &contiguous_index != original_contiguous_index &&
                                                &contiguous_temp != original_contiguous_temp && omp_get_level() == 1;
    }
    checks.check("contiguous-visits-and-values", records_match(contiguous_visits, contiguous_values, 2, bound, 100, 3));
    checks.check("contiguous-private-storage", addresses_match(contiguous_separate, 2, bound));
    checks.check("contiguous-originals-preserved", contiguous_index == 77 && contiguous_temp == 88);

    int cyclic_index = 33;
    int cyclic_temp = 44;
    int* original_cyclic_index = &cyclic_index;
    int* original_cyclic_temp = &cyclic_temp;
    int cyclic_visits[slots] = {};
    int cyclic_values[slots] = {};
    int owners[slots] = {};
    bool cyclic_separate[slots] = {};
    int total = 13;
#pragma omp parallel for private(cyclic_temp, cyclic_index) reduction(+:total) schedule(static, 1)
    for (cyclic_index = 1; cyclic_index <= 7; cyclic_index++) {
        cyclic_temp = 2 * cyclic_index + 5;
        ++cyclic_visits[cyclic_index];
        cyclic_values[cyclic_index] = cyclic_temp;
        cyclic_separate[cyclic_index] = &cyclic_index != original_cyclic_index && &cyclic_temp != original_cyclic_temp;
        owners[cyclic_index] = omp_get_num_threads() == team && omp_get_level() == 1 ? omp_get_thread_num() + 1 : -1;
        total += cyclic_temp;
    }
    bool owners_match = true;
    for (int i = 0; i < slots; ++i) {
        int expected = i >= 1 && i <= 7 ? (i - 1) % team + 1 : 0;
        owners_match = owners_match && owners[i] == expected;
    }
    checks.check("cyclic-visits-and-values", records_match(cyclic_visits, cyclic_values, 1, 8, 5, 2));
    checks.check("cyclic-ranks", owners_match);
    checks.check("cyclic-private-storage", addresses_match(cyclic_separate, 1, 8));
    checks.check("cyclic-originals-preserved", cyclic_index == 33 && cyclic_temp == 44);
    checks.check("separate-reduction-total", total == 104);
    checks.report();
    return checks.passed() ? 0 : 1;
}
