// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void yield_with_nowait() noexcept {
#pragma omp taskyield nowait //! error
}

void yield_with_if() noexcept {
#pragma omp taskyield if(0) //! error
}
