// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid_clauses() {
#pragma omp simd simdlen(8) safelen(4) //! error
    for (int i = 0; i < 8; ++i) {}
#pragma omp simd order(concurrent) safelen(4) //! error
    for (int i = 0; i < 8; ++i) {}
#pragma omp simd nontemporal() //! error
    for (int i = 0; i < 8; ++i) {}
#pragma omp simd simdlen(0) //! error
    for (int i = 0; i < 8; ++i) {}
}
