// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void invalid_master_filter() {
#pragma omp master filter(1) //! warning //! error
    {}
#pragma omp parallel master filter(1) //! warning //! error
    {}
#pragma omp master taskloop filter(1) //! warning //! error
    for (int i = 0; i < 4; ++i) {}
}
