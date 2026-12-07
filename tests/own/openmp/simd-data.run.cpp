// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: simd-data-private-original simd-data-private-alias simd-data-reduce-double simd-data-reduce-float simd-data-reduce-empty simd-data-lastprivate simd-data-private-index

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<7> checks;
    int temporary = 81;
    int* original = &temporary;
    bool distinct[8]{};
    int i = 99;
    double sum = 2.25;
#pragma omp simd private(temporary) reduction(+:sum)
    for (i = 0; i < 8; ++i) {
        temporary = i + 1;
        distinct[i] = &temporary != original;
        sum += temporary * 0.5;
    }
    bool disjoint = true;
    for (int j = 0; j < 8; ++j) disjoint = disjoint && distinct[j];
    checks.check("simd-data-private-original", temporary == 81);
    checks.check("simd-data-private-alias", disjoint);
    checks.check("simd-data-reduce-double", sum == 20.25 && i == 8);

    float fractional = 1.0f;
#pragma omp simd reduction(+:fractional)
    for (int j = 0; j < 4; ++j) fractional += j * 0.5f;
    checks.check("simd-data-reduce-float", fractional == 4.0f);

    int empty_sum = 9;
#pragma omp simd reduction(+:empty_sum)
    for (int j = 3; j < 2; ++j) empty_sum += j;
    checks.check("simd-data-reduce-empty", empty_sum == 9);

    float last = 2.0f;
#pragma omp simd lastprivate(last)
    for (int j = 1; j <= 7; j += 2) last = j * 1.5f;
    checks.check("simd-data-lastprivate", last == 10.5f);

    i = 77;
    int visits[3]{};
#pragma omp simd private(i)
    for (i = 0; i < 3; ++i) visits[i] = i + 1;
    checks.check("simd-data-private-index", visits[0] == 1 && visits[1] == 2 && visits[2] == 3);
    checks.report();
    return checks.passed() ? 0 : 1;
}
