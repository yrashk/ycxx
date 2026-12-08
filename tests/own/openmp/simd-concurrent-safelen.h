#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<1> checks;
    int values[4]{};
#pragma omp simd order(concurrent) safelen(4)
    for (int i = 0; i < 4; ++i) values[i] = i + 1;
    checks.check("simd-concurrent-safelen", values[0] == 1 && values[1] == 2 && values[2] == 3 && values[3] == 4);
    checks.report();
    return checks.passed() ? 0 : 1;
}
