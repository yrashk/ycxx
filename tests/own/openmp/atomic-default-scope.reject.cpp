// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

struct Declaration {
#pragma omp requires atomic_default_mem_order(relaxed) //! error
};

void block() {
#pragma omp requires atomic_default_mem_order(relaxed) //! error
}
