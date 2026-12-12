// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: bare-postincrement relaxed-preincrement acquire-postdecrement release-predecrement acq-rel-add seq-cst-subtract
// CHECKS: bitwise-and bitwise-or bitwise-xor indexed-location-once update-operand-once
// CHECKS: contended-team contended-increments contended-adds

#include <omp.h>
#include "../coverage-checks.h"

constexpr int rounds = 8192;

int counted_index(int& evaluations) noexcept {
    ++evaluations;
    return 1;
}

int counted_addend(int& evaluations) noexcept {
    ++evaluations;
    return 7;
}

void update_counters(int& count, int& weighted, bool* observed, int expected_team) noexcept {
    int rank = omp_get_thread_num();
    if (rank >= 0 && rank < expected_team)
        observed[rank] = omp_get_num_threads() == expected_team && omp_get_level() == 1;
#pragma omp barrier
    for (int i = 0; i < rounds; ++i) {
#pragma omp atomic
        count++;
#pragma omp atomic update relaxed
        weighted += rank + 1;
    }
}

int main() {
    ycxx_test::Checks<14> checks;
    int value = 10;
#pragma omp atomic
    value++;
    checks.check("bare-postincrement", value == 11);
#pragma omp atomic update relaxed
    ++value;
    checks.check("relaxed-preincrement", value == 12);
#pragma omp atomic update acquire
    value--;
    checks.check("acquire-postdecrement", value == 11);
#pragma omp atomic update release
    --value;
    checks.check("release-predecrement", value == 10);
#pragma omp atomic update acq_rel
    value += 9;
    checks.check("acq-rel-add", value == 19);
#pragma omp atomic update seq_cst
    value -= 4;
    checks.check("seq-cst-subtract", value == 15);

    int bits = 10;
#pragma omp atomic update
    bits &= 12;
    checks.check("bitwise-and", bits == 8);
#pragma omp atomic update
    bits |= 3;
    checks.check("bitwise-or", bits == 11);
#pragma omp atomic update
    bits ^= 9;
    checks.check("bitwise-xor", bits == 2);

    int slots[2] = {12, 19};
    int index_evaluations = 0;
    int addend_evaluations = 0;
#pragma omp atomic update
    slots[counted_index(index_evaluations)] += counted_addend(addend_evaluations);
    checks.check("indexed-location-once", index_evaluations == 1 && slots[0] == 12 && slots[1] == 26);
    checks.check("update-operand-once", addend_evaluations == 1);

    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    int count = 7;
    int weighted = 11;
    bool observed[2] = {};
    if (team == 2) {
#pragma omp parallel num_threads(2)
        {
            update_counters(count, weighted, observed, 2);
        }
    } else {
#pragma omp parallel num_threads(1)
        {
            update_counters(count, weighted, observed, 1);
        }
    }
    checks.check("contended-team", observed[0] && observed[team - 1]);
    checks.check("contended-increments", count == 7 + team * rounds);
    checks.check("contended-adds", weighted == 11 + (team == 2 ? 3 : 1) * rounds);
    checks.report();
    return checks.passed() ? 0 : 1;
}
