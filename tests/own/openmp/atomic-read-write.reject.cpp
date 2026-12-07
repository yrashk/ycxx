// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void read_with_release(int& destination, int& source) {
#pragma omp atomic read release //! error
    destination = source;
}

void write_with_acquire(int& destination, int value) {
#pragma omp atomic write acquire //! error
    destination = value;
}
