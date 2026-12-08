// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: arithmetic-quotient-visits arithmetic-remainder-visits arithmetic-empty-remainder arithmetic-negative-start arithmetic-combined-static-chunks arithmetic-standalone-inclusion arithmetic-standalone-static-chunks arithmetic-predeclared-original

#include <omp.h>
#include "../coverage-checks.h"

constexpr int minimum_index = -4;
constexpr int slots_per_thread = 32;
constexpr int max_workers = 3;

void record(int* visits, int index) noexcept {
    int rank = omp_get_thread_num();
    if (rank >= 0 && rank < max_workers) {
        int slot = slots_per_thread - 1;
        if (index >= minimum_index && index < minimum_index + slots_per_thread - 1)
            slot = index - minimum_index;
        ++visits[rank * slots_per_thread + slot];
    }
}

bool exact_visits(const int* visits, int first, int end) noexcept {
    for (int slot = 0; slot < slots_per_thread; ++slot) {
        int index = minimum_index + slot;
        int observed = 0;
        for (int rank = 0; rank < max_workers; ++rank)
            observed += visits[rank * slots_per_thread + slot];
        int expected = index >= first && index < end ? 1 : 0;
        if (observed != expected)
            return false;
    }
    return true;
}

bool cyclic_chunks(const int* visits, int first, int end, int chunk, int team) noexcept {
    for (int index = first; index < end; ++index) {
        int owner = ((index - first) / chunk) % team;
        int slot = index - minimum_index;
        if (visits[owner * slots_per_thread + slot] != 1)
            return false;
    }
    return true;
}

void record_remainder(int work, int tile, int* visits) noexcept {
#pragma omp parallel for schedule(static, 1)
    for (int index = (work / tile) * tile; index < work; ++index)
        record(visits, index);
}

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < max_workers ? limit : max_workers;
    omp_set_num_threads(team);

    int group_visits[max_workers * slots_per_thread]{};
    int work = 23;
    int tile = 4;
#pragma omp parallel for schedule(static)
    for (int group = 0; group < (work + tile - 1) / tile; ++group)
        record(group_visits, group);
    checks.check("arithmetic-quotient-visits", exact_visits(group_visits, 0, 6));

    int tail_visits[max_workers * slots_per_thread]{};
    int empty_visits[max_workers * slots_per_thread]{};
    record_remainder(work, tile, tail_visits);
    record_remainder(20, tile, empty_visits);
    checks.check("arithmetic-remainder-visits", exact_visits(tail_visits, 20, 23));
    checks.check("arithmetic-empty-remainder", exact_visits(empty_visits, 20, 20));

    int negative_visits[max_workers * slots_per_thread]{};
    int signed_origin = -9;
    int positive_input = 3;
#pragma omp parallel for schedule(static, 2)
    for (int index = (signed_origin + 2) / 2; index != (positive_input * 3 + 1) / 2; ++index)
        record(negative_visits, index);
    checks.check("arithmetic-negative-start", exact_visits(negative_visits, -3, 5));
    checks.check("arithmetic-combined-static-chunks",
                 cyclic_chunks(tail_visits, 20, 23, 1, team) &&
                 cyclic_chunks(negative_visits, -3, 5, 2, team));

    int standalone_visits[max_workers * slots_per_thread]{};
    int index = -77;
    int only_in_start = 7;
    int span = 9;
    int after_loop[max_workers]{};
#pragma omp parallel
    {
#pragma omp for schedule(static, 2)
        for (index = (only_in_start + 2) * 2 / 3; index <= span * 3 / 2 - 1; index++)
            record(standalone_visits, index);
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < max_workers)
            after_loop[rank] = index;
    }
    bool original = index == -77 && only_in_start == 7;
    for (int rank = 0; rank < team; ++rank)
        original = original && after_loop[rank] == -77;
    checks.check("arithmetic-standalone-inclusion", exact_visits(standalone_visits, 6, 13));
    checks.check("arithmetic-standalone-static-chunks", cyclic_chunks(standalone_visits, 6, 13, 2, team));
    checks.check("arithmetic-predeclared-original", original);
    checks.report();
    return checks.passed() ? 0 : 1;
}
