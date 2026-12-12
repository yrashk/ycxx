// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: simd-if-true simd-if-false simd-stride simd-last-index simd-concurrent simd-atomic

#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    int limit = 8;
    int values[8]{};
    int i = 99;
#pragma omp simd simdlen(4) safelen(8) if(simd: limit == 8)
    for (i = 0; i < limit; ++i) values[i] = 3 * i;
    bool true_result = true;
    for (int j = 0; j < limit; ++j) true_result = true_result && values[j] == 3 * j;
    checks.check("simd-if-true", true_result);

#pragma omp simd if(limit != 8)
    for (int j = 0; j < limit; ++j) values[j] += 2;
    bool false_result = true;
    for (int j = 0; j < limit; ++j) false_result = false_result && values[j] == 3 * j + 2;
    checks.check("simd-if-false", false_result);

    int stepped[8]{};
#pragma omp simd nontemporal(stepped, values)
    for (i = 1; i <= 6; i += 2) {
        if (i == 3) continue;
        stepped[i] = values[i];
    }
    checks.check("simd-stride", stepped[1] == 5 && stepped[2] == 0 && stepped[3] == 0 && stepped[5] == 17);
    checks.check("simd-last-index", i == 7);

    int concurrent_values[8]{};
#pragma omp simd order(concurrent)
    for (int j = 0; j < limit; ++j) concurrent_values[j] = values[j] + j;
    bool concurrent_result = true;
    for (int j = 0; j < limit; ++j) concurrent_result = concurrent_result && concurrent_values[j] == 4 * j + 2;
    checks.check("simd-concurrent", concurrent_result);

    int total = 0;
#pragma omp simd
    for (int j = 0; j < limit; ++j) {
#pragma omp atomic update
        total += j;
    }
    checks.check("simd-atomic", total == 28);
    checks.report();
    return checks.passed() ? 0 : 1;
}
