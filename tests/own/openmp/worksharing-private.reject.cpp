// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void forbid_const_private(double* output, int bound) {
    const double value = 2.5;
#pragma omp for private(value) //! error
    for (int i = 0; i < bound; ++i) {
        output[i] = value;
    }
}
