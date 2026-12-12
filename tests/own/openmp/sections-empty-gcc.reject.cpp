// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void empty_sections() noexcept {
#pragma omp parallel
    {
#pragma omp sections
        {
        } //! error
    }
}
