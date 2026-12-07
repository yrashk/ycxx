// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: implicit-reference-shared-total implicit-reference-private-storage implicit-reference-original-binding

#include <omp.h>
#include "../coverage-checks.h"

bool add_odds(int& item, int bound, int* distinct, int team) noexcept {
    int* original = &item;
    bool restored[2]{};
#pragma omp parallel shared(item)
    {
        int rank = omp_get_thread_num();
#pragma omp for schedule(static, 2) reduction(+:item)
        for (int i = 0; i < bound; ++i) {
            distinct[i] = &item != original;
            item += 2 * i + 1;
        }
        if (rank >= 0 && rank < 2)
            restored[rank] = &item == original;
    }
    return &item == original && restored[0] && restored[team - 1];
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    int first = 19;
    int second = -6;
    int first_distinct[7]{};
    int second_distinct[4]{};
    bool first_restored = add_odds(first, 7, first_distinct, team);
    bool second_restored = add_odds(second, 4, second_distinct, team);
    bool distinct = true;
    for (int i = 0; i < 7; ++i)
        distinct = distinct && first_distinct[i] == 1;
    for (int i = 0; i < 4; ++i)
        distinct = distinct && second_distinct[i] == 1;
    checks.check("implicit-reference-shared-total", first == 68 && second == 10);
    checks.check("implicit-reference-private-storage", distinct);
    checks.check("implicit-reference-original-binding", first_restored && second_restored);
    checks.report();
    return checks.passed() ? 0 : 1;
}
