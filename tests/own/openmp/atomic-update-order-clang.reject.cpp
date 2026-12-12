// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void bare_update_with_acquire(int& target) {
#pragma omp atomic acquire //! error
    ++target;
}

void explicit_update_with_acq_rel(int& target) {
#pragma omp atomic update acq_rel //! error
    target += 2;
}
