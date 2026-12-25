// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void preceding_atomic(int& value) {
#pragma omp atomic update
    ++value;
}

#pragma omp requires atomic_default_mem_order(relaxed) //! error
