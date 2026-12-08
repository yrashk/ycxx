// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: private-reference-all-contributions private-reference-original-binding private-reference-empty-preserves

#include <omp.h>
#include "../coverage-checks.h"

void add_to_each_original(int& item, int rank, bool* all_contributions,
                          bool* restored_binding, bool* empty_preserves) noexcept {
    int* original = &item;
    int initial = item;
#pragma omp for schedule(static, 2) reduction(original(private), +:item)
    for (int i = 0; i < 5; ++i)
        item += 3 * i + 2;

    bool combined = item == initial + 40;
    bool same_address = &item == original;
    int combined_value = item;
    int empty = 0;
#pragma omp for schedule(static) reduction(original(private), +:item)
    for (int i = 0; i < empty; ++i)
        item += i + 1;

    if (rank >= 0 && rank < 2) {
        all_contributions[rank] = combined;
        restored_binding[rank] = same_address && &item == original;
        empty_preserves[rank] = item == combined_value;
    }
}

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    bool all_contributions[2]{};
    bool restored_binding[2]{};
    bool empty_preserves[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int per_task = 13 + rank * 11;
        add_to_each_original(per_task, rank, all_contributions, restored_binding, empty_preserves);
        if (rank >= 0 && rank < 2)
            all_contributions[rank] = all_contributions[rank] && per_task == 53 + rank * 11;
    }
    checks.check("private-reference-all-contributions", all_contributions[0] && all_contributions[team - 1]);
    checks.check("private-reference-original-binding", restored_binding[0] && restored_binding[team - 1]);
    checks.check("private-reference-empty-preserves", empty_preserves[0] && empty_preserves[team - 1]);
    checks.report();
    return checks.passed() ? 0 : 1;
}
