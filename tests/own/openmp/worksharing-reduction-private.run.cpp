// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: private-first-visits private-first-originals private-second-visits private-cyclic-owners
// CHECKS: private-second-originals private-empty-originals private-copy-and-restored-binding

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slots = 8;

struct IterationRecord {
    int visits;
    int owner;
    bool separate;
};

struct TaskRecord {
    int first;
    int changed;
    int second;
    int after_empty;
    bool rebound;
};

void reduce_private_originals(int bound, int team, IterationRecord* first, IterationRecord* second,
                              int* empty_visits, TaskRecord* results) noexcept {
    int rank = omp_get_thread_num();
    int total = 5 + 10 * rank;
    int* original = &total;
#pragma omp for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        ++first[i].visits;
        first[i].separate = &total != original;
        total += i + 1;
    }
    int first_result = total;
    bool rebound = &total == original && total == *original;
    *original += 2 + rank;
    int changed = total;

#pragma omp for schedule(static, 2) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        ++second[i].visits;
        second[i].owner = omp_get_num_threads() == team && omp_get_level() == 1 ? omp_get_thread_num() + 1 : -1;
        second[i].separate = &total != original;
        total += 2 * (i + 1);
    }
    int second_result = total;
    rebound = rebound && &total == original && total == *original;

    int empty_bound = 0;
#pragma omp for schedule(static) reduction(+:total)
    for (int i = 0; i < empty_bound; ++i) {
        ++empty_visits[i];
        total += i + 1;
    }
    if (rank >= 0 && rank < team) {
        results[rank].first = first_result;
        results[rank].changed = changed;
        results[rank].second = second_result;
        results[rank].after_empty = total;
        results[rank].rebound = rebound && &total == original && total == *original;
    }
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bound = 7;
    IterationRecord first[slots] = {};
    IterationRecord second[slots] = {};
    int empty_visits[slots] = {};
    TaskRecord results[2] = {};
#pragma omp parallel
    {
        reduce_private_originals(bound, team, first, second, empty_visits, results);
    }

    bool first_visits = true;
    bool second_visits = true;
    bool owners = true;
    bool binding = true;
    bool empty = true;
    for (int i = 0; i < slots; ++i) {
        bool visited = i < bound;
        first_visits = first_visits && first[i].visits == (visited ? 1 : 0);
        second_visits = second_visits && second[i].visits == (visited ? 1 : 0);
        owners = owners && second[i].owner == (visited ? (i / 2) % team + 1 : 0);
        if (visited)
            binding = binding && first[i].separate && second[i].separate;
        empty = empty && empty_visits[i] == 0;
    }
    bool first_originals = true;
    bool second_originals = true;
    for (int rank = 0; rank < team; ++rank) {
        int expected_first = 5 + 10 * rank + 28;
        int expected_changed = expected_first + 2 + rank;
        int expected_second = expected_changed + 56;
        first_originals = first_originals && results[rank].first == expected_first;
        second_originals = second_originals && results[rank].second == expected_second;
        empty = empty && results[rank].after_empty == expected_second;
        binding = binding && results[rank].rebound && results[rank].changed == expected_changed;
    }
    checks.check("private-first-visits", first_visits);
    checks.check("private-first-originals", first_originals);
    checks.check("private-second-visits", second_visits);
    checks.check("private-cyclic-owners", owners);
    checks.check("private-second-originals", second_originals);
    checks.check("private-empty-originals", empty);
    checks.check("private-copy-and-restored-binding", binding);
    checks.report();
    return checks.passed() ? 0 : 1;
}
