// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid() {
    int sum = 0;
#pragma omp taskloop nogroup nogroup //! error
    for (int i = 0; i < 4; ++i) sum += i;
#pragma omp taskloop nogroup reduction(+: sum) //! error
    for (int i = 0; i < 4; ++i) sum += i;
#pragma omp taskloop reduction(+: sum) nogroup //! error
    for (int i = 0; i < 4; ++i) sum += i;
}
