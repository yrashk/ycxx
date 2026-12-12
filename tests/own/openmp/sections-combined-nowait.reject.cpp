// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// MATCH: expected num_threads, shared, or default\(shared\) on OpenMP parallel sections

void combined_nowait(int* output) noexcept {
#pragma omp parallel sections nowait //! error
    {
        output[0] = 31;
#pragma omp section
        output[1] = 37;
    }
}
