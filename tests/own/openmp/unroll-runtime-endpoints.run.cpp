// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: runtime-endpoints-positive-start runtime-endpoints-negative-start runtime-endpoints-zero-start

#include "../coverage-checks.h"

bool full_unroll_preserves_iterations(int input, int expected_start) noexcept {
    int first = input % 10;
    int values[4]{};
    int count = 0;
#pragma omp unroll full
    for (int index = first; index < first + 4; ++index) {
        if (count < 4)
            values[count] = index;
        ++count;
    }
    if (count != 4)
        return false;
    for (int offset = 0; offset < 4; ++offset) {
        if (values[offset] != expected_start + offset)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<3> checks;
    checks.check("runtime-endpoints-positive-start", full_unroll_preserves_iterations(28, 8));
    checks.check("runtime-endpoints-negative-start", full_unroll_preserves_iterations(-23, -3));
    checks.check("runtime-endpoints-zero-start", full_unroll_preserves_iterations(40, 0));
    checks.report();
    return checks.passed() ? 0 : 1;
}
