// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

int concurrent_atomic_update() noexcept {
    int total = 7;
#pragma omp parallel
    {
#pragma omp loop order(concurrent)
        for (int index = 0; index < 5; ++index) {
#pragma omp atomic update //! error
            total += index + 2;
        }
    }
    return total;
}
