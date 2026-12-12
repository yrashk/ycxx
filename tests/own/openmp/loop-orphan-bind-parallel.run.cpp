// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: loop-orphan-concurrent-exactly-once loop-orphan-private-temporary loop-orphan-complete-before-resume loop-orphan-empty-range

#include <omp.h>
#include "../coverage-checks.h"

bool record_range(int first, int end, int rank, int* visits, int* values) noexcept {
    int temporary = -23;
#pragma omp loop bind(parallel) order(concurrent) private(temporary)
    for (int index = first; index < end; ++index) {
        temporary = index * index + 10;
        if (rank >= 0 && rank < 2) {
            int slot = 8 * rank + index + 3;
            visits[slot] += 1;
            values[slot] = temporary;
        }
    }

    bool finished = temporary == -23;
    for (int i = first; i < end; ++i) {
        int count = visits[i + 3] + visits[i + 11];
        int value = values[i + 3] + values[i + 11];
        finished = finished && count == 1 && value == i * i + 10;
    }
    return finished;
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int visits[16]{};
    int values[16]{};
    int empty_visits[16]{};
    int empty_values[16]{};
    bool completed[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        bool finished = record_range(-3, 4, rank, visits, values);
        bool empty_finished = record_range(1, 1, rank, empty_visits, empty_values);
        if (rank >= 0 && rank < 2)
            completed[rank] = finished && empty_finished && omp_get_num_threads() == team;
    }

    bool exactly_once = visits[7] == 0 && visits[15] == 0;
    bool correct_values = values[7] == 0 && values[15] == 0;
    bool empty = true;
    for (int slot = 0; slot < 8; ++slot) {
        if (slot < 7) {
            int index = slot - 3;
            exactly_once = exactly_once && visits[slot] + visits[8 + slot] == 1;
            correct_values = correct_values && values[slot] + values[8 + slot] == index * index + 10;
        }
        empty = empty && empty_visits[slot] == 0 && empty_values[slot] == 0 &&
                empty_visits[8 + slot] == 0 && empty_values[8 + slot] == 0;
    }

    checks.check("loop-orphan-concurrent-exactly-once", exactly_once);
    checks.check("loop-orphan-private-temporary", correct_values);
    checks.check("loop-orphan-complete-before-resume", completed[0] && completed[team - 1]);
    checks.check("loop-orphan-empty-range", empty);
    checks.report();
    return checks.passed() ? 0 : 1;
}
