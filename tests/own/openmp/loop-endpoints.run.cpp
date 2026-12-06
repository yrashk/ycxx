// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: positive-start-visits positive-start-cyclic-owners inclusive-endpoint-reduction empty-interval singleton-interval
// CHECKS: standalone-nowait-visits predeclared-index-storage predeclared-index-restored nowait-peer-progress

#include <omp.h>
#include "../coverage-checks.h"

constexpr int visit_slots = 12;

bool exact_visits(const int* visits, int first, int last) {
    for (int i = 0; i < visit_slots; ++i) {
        if (visits[i] != (i >= first && i <= last ? 1 : 0))
            return false;
    }
    return true;
}

int wait_for_payload(const int& ready, const int& payload) noexcept {
    int seen = 0;
    do {
#pragma omp atomic read acquire
        seen = ready;
    } while (seen == 0);
    return payload;
}

int main() {
    ycxx_test::Checks<9> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bound = 10;
    int cyclic_visits[visit_slots] = {};
    int cyclic_owners[visit_slots] = {};
    int total = 17;
#pragma omp parallel for schedule(static, 2) reduction(+:total)
    for (int i = 4; i <= bound; i++) {
        ++cyclic_visits[i];
        cyclic_owners[i] = omp_get_num_threads() == team && omp_get_level() == 1 ? omp_get_thread_num() + 1 : -1;
        total += i;
    }
    bool owners_match = true;
    for (int i = 0; i < visit_slots; ++i) {
        int expected = i >= 4 && i <= bound ? ((i - 4) / 2) % team + 1 : 0;
        owners_match = owners_match && cyclic_owners[i] == expected;
    }
    checks.check("positive-start-visits", exact_visits(cyclic_visits, 4, bound));
    checks.check("positive-start-cyclic-owners", owners_match);
    checks.check("inclusive-endpoint-reduction", total == 66);

    int empty_visits[visit_slots] = {};
    int empty_total = 9;
#pragma omp parallel for schedule(static) reduction(+:empty_total)
    for (int i = 6; i <= 5; ++i) {
        ++empty_visits[i];
        empty_total += i;
    }
    checks.check("empty-interval", exact_visits(empty_visits, 6, 5) && empty_total == 9);

    int singleton_visits[visit_slots] = {};
    int singleton_total = 9;
#pragma omp parallel for schedule(static) reduction(+:singleton_total)
    for (int i = 6; i <= 6; ++i) {
        ++singleton_visits[i];
        singleton_total += i;
    }
    checks.check("singleton-interval", exact_visits(singleton_visits, 6, 6) && singleton_total == 15);

    int index = 17;
    int nowait_visits[visit_slots] = {};
    int nowait_owners[visit_slots] = {};
    bool separate_storage[visit_slots] = {};
    bool enclosing_restored[2] = {};
    int ready = 0;
    int payload = 0;
    int received = 0;
#pragma omp parallel private(index)
    {
        int rank = omp_get_thread_num();
        index = 70 + rank;
        int* enclosing_index = &index;
#pragma omp for schedule(static, 1) nowait
        for (index = 4; index <= 5; ++index) {
            ++nowait_visits[index];
            nowait_owners[index] = omp_get_thread_num() + 1;
            separate_storage[index] = &index != enclosing_index;
            if (index == 4 && omp_get_num_threads() > 1)
                received = wait_for_payload(ready, payload);
        }
        if (rank >= 0 && rank < team)
            enclosing_restored[rank] = index == 70 + rank;
        if (rank == 1) {
            // The peer reaches this write only after leaving the worksharing loop.
            payload = 81;
#pragma omp atomic write release
            ready = 1;
        }
    }
    checks.check("standalone-nowait-visits", exact_visits(nowait_visits, 4, 5) &&
                                            nowait_owners[4] == 1 && nowait_owners[5] == team);
    checks.check("predeclared-index-storage", separate_storage[4] && separate_storage[5]);
    checks.check("predeclared-index-restored", enclosing_restored[0] && enclosing_restored[team - 1] && index == 17);
    checks.check("nowait-peer-progress", team == 2 ? ready == 1 && received == 81 : ready == 0 && received == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
