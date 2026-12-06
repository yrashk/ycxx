// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void read_with_acq_rel(int& destination, int& source) {
#pragma omp atomic read acq_rel //! error
    destination = source;
}

void write_with_acq_rel(int& destination, int value) {
#pragma omp atomic write acq_rel //! error
    destination = value;
}
