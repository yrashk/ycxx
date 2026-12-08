// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void unsupported_master() {
#pragma omp master //! error
    {}
#pragma omp parallel master //! error
    {}
#pragma omp master taskloop //! error
    for (int i = 0; i < 4; ++i) {}
}
