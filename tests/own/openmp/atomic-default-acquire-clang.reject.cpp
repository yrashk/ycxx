// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

#pragma omp requires atomic_default_mem_order(acquire) //! error
