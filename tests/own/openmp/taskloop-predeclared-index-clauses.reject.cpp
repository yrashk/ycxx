// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid_index_attributes(int* values) {
    int i = 0;
#pragma omp taskloop shared(i) //! error
    for (i = 0; i < 4; ++i) {
        values[i] = i;
    }
#pragma omp taskloop firstprivate(i) //! error
    for (i = 0; i < 4; ++i) {
        values[i] = i;
    }
#pragma omp taskloop reduction(+: i) //! error
    for (i = 0; i < 4; ++i) {
        values[i] = i;
    }
}
