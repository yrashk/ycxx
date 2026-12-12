// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void rejected_relaxed_modifier() {
#pragma omp parallel num_threads(relaxed:2) //! error
    {}
}
