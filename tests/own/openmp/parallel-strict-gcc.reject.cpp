// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void rejected_prescriptiveness() {
#pragma omp parallel num_threads(strict:2) //! error
    {}
#pragma omp parallel num_threads(relaxed:2) //! error
    {}
}
