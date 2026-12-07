// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void preceding_atomic(int& value) {
#pragma omp atomic update relaxed
    ++value;
}

#pragma omp requires atomic_default_mem_order(seq_cst) //! error
