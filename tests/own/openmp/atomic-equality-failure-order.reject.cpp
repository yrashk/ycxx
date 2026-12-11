// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void release_failure(int& value, int expected) noexcept {
#pragma omp atomic compare fail(release) //! error
    if (value == expected) {
        value = 14;
    }
}

void failure_without_compare(int& value) noexcept {
#pragma omp atomic update fail(acquire) //! error
    value += 2;
}
