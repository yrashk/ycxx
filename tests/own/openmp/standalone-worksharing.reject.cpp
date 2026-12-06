// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void nested_worksharing(int bound, int* output) {
#pragma omp parallel for schedule(static)
    for (int i = 0; i < bound; ++i) {
#pragma omp for schedule(static) //! error
        for (int j = 0; j < bound; ++j) {
            output[i] = j;
        }
    }
}
