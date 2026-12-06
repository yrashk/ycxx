// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void single_in_worksharing(int bound, int* output) {
#pragma omp parallel for schedule(static)
    for (int i = 0; i < bound; ++i) {
#pragma omp single //! error
        {
            output[i] = i;
        }
    }
}

void barrier_in_single() {
#pragma omp parallel
    {
#pragma omp single
        {
#pragma omp barrier //! error
        }
    }
}
