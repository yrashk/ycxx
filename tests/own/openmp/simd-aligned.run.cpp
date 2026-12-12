// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: aligned-combined-simd aligned-standalone-simd aligned-worksharing-simd aligned-simd-atomic

#include "../coverage-checks.h"

struct alignas(16) AlignedValues { int elements[17]; };

int main() {
    ycxx_test::Checks<4> checks;
    AlignedValues storage{};
    int (&values)[17] = storage.elements;
    int* data = values;
    int updates = 0;
#pragma omp parallel for simd aligned(values,data:16) num_threads(4) simdlen(4) safelen(8)
    for (int i = 0; i < 17; ++i) {
        data[i] = i + 1;
#pragma omp atomic update
        updates += 1;
    }
    bool written = true;
    for (int i = 0; i < 17; ++i) written = written && values[i] == i + 1;
    checks.check("aligned-combined-simd", written && reinterpret_cast<unsigned long>(data) % 16 == 0);
    checks.check("aligned-simd-atomic", updates == 17);

#pragma omp simd aligned(data) simdlen(2)
    for (int i = 0; i < 17; ++i) data[i] *= 2;
    bool doubled = true;
    for (int i = 0; i < 17; ++i) doubled = doubled && values[i] == 2 * (i + 1);
    checks.check("aligned-standalone-simd", doubled);

    int (&view)[17] = values;
#pragma omp parallel num_threads(4)
    {
#pragma omp for simd aligned(view:16) safelen(4) schedule(static,2) simdlen(2)
        for (int i = 0; i < 17; ++i) view[i] += i;
    }
    bool changed = true;
    for (int i = 0; i < 17; ++i) changed = changed && values[i] == 3 * i + 2;
    checks.check("aligned-worksharing-simd", changed);
    checks.report();
    return checks.passed() ? 0 : 1;
}
