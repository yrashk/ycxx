// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void invalid_orders(int* output) {
#pragma omp parallel for order(reproducible concurrent) //! error
    for (int i = 0; i < 4; ++i) {
        output[i] = i;
    }
#pragma omp for order(unconstrained concurrent) //! error
    for (int i = 0; i < 4; ++i) {
        output[i] = i;
    }
}
