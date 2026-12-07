// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void non_strict_order(int& current, int candidate) noexcept {
#pragma omp atomic compare //! error
    if (current <= candidate) {
        current = candidate;
    }
}

void incorrect_ternary_fallback(int& current, int candidate) noexcept {
#pragma omp atomic compare //! error
    current = current < candidate ? candidate : 0;
}
