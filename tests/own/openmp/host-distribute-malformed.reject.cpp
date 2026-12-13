// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid_distribute() {
    int values[4]{};
#pragma omp teams distribute default(none) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
#pragma omp distribute //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
#pragma omp teams distribute dist_schedule(static, 0) //! error
    for (int i = 0; i < 4; ++i) values[i] = i;
}
