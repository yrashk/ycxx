// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: omp-calloc-overflow omp-aligned-calloc-overflow

#include <omp.h>
#include <stddef.h>
#include <stdint.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    const size_t count = SIZE_MAX / 64 + 1;
    void* regular = omp_calloc(count, 64);
    void* aligned = omp_aligned_calloc(64, count, 64);
    checks.check("omp-calloc-overflow", regular == nullptr);
    checks.check("omp-aligned-calloc-overflow", aligned == nullptr);
    omp_free(regular);
    omp_free(aligned);
    checks.report();
    return checks.passed() ? 0 : 1;
}
