#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    int i = 77;
    int visited = 0;
#pragma omp simd private(i)
    for (i = 0; i < 3; ++i) visited += i + 1;
    checks.check("simd-data-explicit-private-index", i == EXPECTED_PRIVATE_INDEX && visited == 6);
    i = 77;
#pragma omp simd private(i)
    for (i = 5; i < 3; ++i) {}
    checks.check("simd-data-explicit-private-empty", i == 77);
    checks.report();
    return checks.passed() ? 0 : 1;
}
