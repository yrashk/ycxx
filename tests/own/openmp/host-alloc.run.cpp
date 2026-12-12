// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: omp-default-alloc omp-zeroed-alloc omp-aligned-alloc omp-aligned-zeroed-alloc omp-zero-size-alloc

#include <omp.h>
#include <stdint.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    auto* raw = static_cast<unsigned char*>(omp_alloc(64));
    bool writable = raw != nullptr;
    if (raw) {
        raw[0] = 7;
        raw[63] = 9;
        writable = raw[0] == 7 && raw[63] == 9;
    }
    checks.check("omp-default-alloc", writable);
    omp_free(raw);

    auto* cleared = static_cast<unsigned char*>(omp_calloc(4, 16, omp_null_allocator));
    bool zeroed = cleared != nullptr;
    for (int i = 0; i < 64 && zeroed; ++i) zeroed = cleared[i] == 0;
    checks.check("omp-zeroed-alloc", zeroed);
    omp_free(cleared, omp_null_allocator);

    auto* aligned = static_cast<unsigned char*>(omp_aligned_alloc(64, 128, omp_default_mem_alloc));
    const bool aligned_ok = aligned && reinterpret_cast<uintptr_t>(aligned) % 64 == 0;
    checks.check("omp-aligned-alloc", aligned_ok);
    omp_free(aligned, omp_default_mem_alloc);

    auto* aligned_zero = static_cast<unsigned char*>(omp_aligned_calloc(128, 2, 128));
    bool aligned_zero_ok = aligned_zero && reinterpret_cast<uintptr_t>(aligned_zero) % 128 == 0;
    for (int i = 0; i < 256 && aligned_zero_ok; ++i) aligned_zero_ok = aligned_zero[i] == 0;
    checks.check("omp-aligned-zeroed-alloc", aligned_zero_ok);
    omp_free(aligned_zero);

    auto* empty = omp_alloc(0);
    checks.check("omp-zero-size-alloc", empty == nullptr);
    omp_free(empty);
    checks.report();
    return checks.passed() ? 0 : 1;
}
