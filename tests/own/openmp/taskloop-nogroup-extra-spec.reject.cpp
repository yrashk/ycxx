// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid() {
#pragma omp taskloop nogroup(1) num_tasks(0) //! error
    for (int i = 0; i < 4; ++i) {}
}
