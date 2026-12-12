// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid_order(int* output) {
#pragma omp parallel for order(concurrent) order(concurrent) //! error
    for (int i = 0; i < 4; ++i) {
        output[i] = i;
    }
#pragma omp for order(reproducible concurrent) //! error
    for (int i = 0; i < 4; ++i) {
        output[i] = i;
    }
}
