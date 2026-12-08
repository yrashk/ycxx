// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void invalid_granularity(int* values) {
#pragma omp taskloop grainsize(0) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
#pragma omp taskloop num_tasks(strict: -1) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
}
