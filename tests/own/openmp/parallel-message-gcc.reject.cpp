// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void rejected_error_action() {
#pragma omp parallel message("unrecognized in pinned GCC") //! error
    {}
#pragma omp parallel severity(warning) //! error
    {}
}
