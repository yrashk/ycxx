// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void update_minimum(int& current, int candidate) noexcept {
#pragma omp atomic compare //! error
    if (candidate < current) current = candidate;
}
