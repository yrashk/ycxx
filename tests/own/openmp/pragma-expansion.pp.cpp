// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// PP-EXPECT: void update(int bound) {
// PP-EXPECT: int total = 0;
// PP-EXPECT: #pragma omp parallel for schedule(static) reduction(+:total)
// PP-EXPECT: for (int i = 0; i < bound; ++i) { total += i; }
// PP-EXPECT: #pragma omp parallel for schedule(static) reduction(+:total)
// PP-EXPECT: for (int i = 0; i < bound; ++i) { total += i; }
// PP-EXPECT: }

#define ACCUMULATOR total

void update(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static) reduction(+:ACCUMULATOR)
    for (int i = 0; i < bound; ++i) { total += i; }
    _Pragma("omp parallel for schedule(static) reduction(+:ACCUMULATOR)")
    for (int i = 0; i < bound; ++i) { total += i; }
}
