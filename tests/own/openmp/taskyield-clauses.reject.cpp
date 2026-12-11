// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void nowait_clause() noexcept {
#pragma omp taskyield nowait //! error
}

void if_clause() noexcept {
#pragma omp taskyield if(0) //! error
}
