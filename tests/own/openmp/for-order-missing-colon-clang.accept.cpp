// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void recovered_orders(int* output) {
#pragma omp parallel for order(reproducible concurrent) //! warning
    for (int i = 0; i < 4; ++i) {
        output[i] = i;
    }
#pragma omp for order(unconstrained concurrent) //! warning
    for (int i = 0; i < 4; ++i) {
        output[i] = i;
    }
}
