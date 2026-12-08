// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid_simd() {
#pragma omp simd
    for (int i = 0; i < 8; ++i) {
#pragma omp task //! error
        {}
    }
#pragma omp simd
    for (int i = 0; i < 8; ++i) break; //! error
#pragma omp simd //! error
    for (int i = 0; i < 8; i += 0) {}
}
