// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: parallel-call-results parallel-shared-stores parallel-call-context loop-shared-stores loop-call-reduction loop-call-context

#include <omp.h>
#include "../coverage-checks.h"

int scaled_sum(int value, int offset) {
    return 3 * value + offset;
}

int store_and_return(int* slots, int index, int value) {
    slots[index] = value;
    return value + index;
}

static_assert(!noexcept(scaled_sum(0, 0)));
static_assert(!noexcept(store_and_return(nullptr, 0, 0)));

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int parallel_slots[2] = {};
    int parallel_results[2] = {};
    bool parallel_context[2] = {};
    int offset = 5;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < team) {
            int value = scaled_sum(rank, offset);
            parallel_results[rank] = store_and_return(parallel_slots, rank, value);
            parallel_context[rank] = omp_get_level() == 1 && omp_get_num_threads() == team;
        }
    }
    checks.check("parallel-call-results", parallel_results[0] == 5 && parallel_results[1] == (team == 2 ? 9 : 0));
    checks.check("parallel-shared-stores", parallel_slots[0] == 5 && parallel_slots[1] == (team == 2 ? 8 : 0));
    checks.check("parallel-call-context", parallel_context[0] && parallel_context[team - 1]);

    int bound = 7;
    int total = 7;
    int loop_slots[8] = {};
    bool loop_context[7] = {};
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        int value = scaled_sum(i, 2);
        total += store_and_return(loop_slots, i, value);
        loop_context[i] = omp_get_level() == 1 && omp_get_num_threads() == team;
    }
    bool stores_match = loop_slots[7] == 0;
    bool context_matches = true;
    for (int i = 0; i < bound; ++i) {
        stores_match = stores_match && loop_slots[i] == 3 * i + 2;
        context_matches = context_matches && loop_context[i];
    }
    checks.check("loop-shared-stores", stores_match);
    checks.check("loop-call-reduction", total == 105);
    checks.check("loop-call-context", context_matches);
    checks.report();
    return checks.passed() ? 0 : 1;
}
