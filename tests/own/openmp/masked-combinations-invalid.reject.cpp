// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid_masked() {
#pragma omp masked taskloop filter(1) filter(0) //! error
    for (int i = 0; i < 4; ++i) {}
#pragma omp parallel masked filter(1) filter(0) //! error
    {}
}
