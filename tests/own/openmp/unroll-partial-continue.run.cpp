// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: unroll-continue-all-entries unroll-continue-preserves-effects

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    int visits[13]{};
    int effects[13]{};
    int count = 0;
#pragma omp unroll partial(4)
    for (int index = 2; index < 15; ++index) {
        ++visits[index - 2];
        if (index == 2 || index == 7 || index == 9 || index == 14)
            continue;
        if (count < 13)
            effects[count] = index;
        ++count;
    }

    bool all_entries = true;
    for (int iteration = 0; iteration < 13; ++iteration)
        all_entries = all_entries && visits[iteration] == 1;
    int expected[9]{3, 4, 5, 6, 8, 10, 11, 12, 13};
    bool correct_effects = count == 9;
    for (int effect = 0; effect < 9; ++effect)
        correct_effects = correct_effects && effects[effect] == expected[effect];

    checks.check("unroll-continue-all-entries", all_entries);
    checks.check("unroll-continue-preserves-effects", correct_effects);
    checks.report();
    return checks.passed() ? 0 : 1;
}
