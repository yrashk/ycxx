// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void order_with_suffix(int suffix) noexcept {
#pragma omp flush seq_cst(suffix) //! error
}
