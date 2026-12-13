// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void recovered() {
#pragma omp taskloop nogroup(1) num_tasks(0) //! warning
    for (int i = 0; i < 4; ++i) {}
}
