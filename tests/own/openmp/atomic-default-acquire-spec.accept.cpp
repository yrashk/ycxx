// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

#pragma omp requires atomic_default_mem_order(acquire)

void writes_with_default(int& value) {
#pragma omp atomic write
    value = 43;
}
