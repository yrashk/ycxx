// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: shared-repeated-visits shared-cyclic-owners shared-first-result shared-repeated-result
// CHECKS: shared-empty-result shared-original-binding shared-clause-only-original

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slots = 8;

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bound = 7;
    int empty_bound = 0;
    int total = 17;
    int* original = &total;
    int visits[2 * slots] = {};
    int owners[2 * slots] = {};
    bool private_addresses[2 * slots] = {};
    int snapshots[4] = {};
    bool rebound[4] = {};
    int empty_visits[slots] = {};
    int after_empty[2] = {};
    int untouched = 29;
    int clause_only_visits[slots] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
        for (int round = 0; round < 2; ++round) {
#pragma omp for schedule(static, 2) reduction(+:total)
            for (int i = 0; i < bound; ++i) {
                int slot = round * slots + i;
                ++visits[slot];
                owners[slot] = omp_get_num_threads() == team && omp_get_level() == 1 ? omp_get_thread_num() + 1 : -1;
                private_addresses[slot] = &total != original;
                total += i + 1;
            }
            if (assigned) {
                int slot = 2 * round + rank;
                snapshots[slot] = total;
                rebound[slot] = &total == original && total == *original;
            }
            // Finish every read of this round's shared result before the next reduction.
#pragma omp barrier
        }
#pragma omp for schedule(static) reduction(+:total)
        for (int i = 0; i < empty_bound; ++i) {
            ++empty_visits[i];
            total += i + 1;
        }
        if (assigned)
            after_empty[rank] = total;

#pragma omp for schedule(static) reduction(+:untouched)
        for (int i = 0; i < bound; ++i) {
            ++clause_only_visits[i];
        }
    }

    bool all_visits = true;
    bool all_owners = true;
    bool binding = true;
    for (int i = 0; i < 2 * slots; ++i) {
        int iteration = i % slots;
        bool visited = iteration < bound;
        all_visits = all_visits && visits[i] == (visited ? 1 : 0);
        all_owners = all_owners && owners[i] == (visited ? (iteration / 2) % team + 1 : 0);
        if (visited)
            binding = binding && private_addresses[i];
    }
    bool empty = true;
    bool clause_only_ran = true;
    for (int i = 0; i < slots; ++i) {
        empty = empty && empty_visits[i] == 0;
        clause_only_ran = clause_only_ran && clause_only_visits[i] == (i < bound ? 1 : 0);
    }
    int last = team - 1;
    checks.check("shared-repeated-visits", all_visits);
    checks.check("shared-cyclic-owners", all_owners);
    checks.check("shared-first-result", snapshots[0] == 45 && snapshots[last] == 45);
    checks.check("shared-repeated-result", snapshots[2] == 73 && snapshots[2 + last] == 73);
    checks.check("shared-empty-result", empty && total == 73 && after_empty[0] == 73 && after_empty[last] == 73);
    checks.check("shared-original-binding", binding && rebound[0] && rebound[last] && rebound[2] && rebound[2 + last]);
    checks.check("shared-clause-only-original", clause_only_ran && untouched == 29);
    checks.report();
    return checks.passed() ? 0 : 1;
}
