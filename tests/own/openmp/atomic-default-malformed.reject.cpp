// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

#pragma omp requires atomic_default_mem_order(unknown_order) //! error
#pragma omp requires atomic_default_mem_order(seq_cst) atomic_default_mem_order(seq_cst) //! error
