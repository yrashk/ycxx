#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    int i = 9;
    int visits = 0;
#pragma omp simd
    for (i = 11; i < 6; i += 2) ++visits;
    checks.check("simd-empty-index", i == EXPECTED_EMPTY_INDEX);
    checks.check("simd-empty-no-visits", visits == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
