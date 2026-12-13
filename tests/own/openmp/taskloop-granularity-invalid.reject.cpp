// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid_granularity(int* values) {
#pragma omp taskloop num_tasks(3) grainsize(4) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
#pragma omp taskloop grainsize(strict: 0) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
#pragma omp taskloop num_tasks(-1) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
}
