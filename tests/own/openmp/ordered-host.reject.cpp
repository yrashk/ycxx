// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void no_binding(int* result) {
#pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < 7; ++i) {
#pragma omp ordered //! error
        { result[i] = i; }
    }
}
