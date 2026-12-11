// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid_alignment(int* data, int scalar) {
#pragma omp simd aligned(scalar:64) //! error
    for (int i = 0; i < 5; ++i) data[i]++;
#pragma omp simd aligned(data:64) aligned(data:32) //! error
    for (int i = 0; i < 5; ++i) data[i]++;
#pragma omp parallel for simd simdlen(4) safelen(2) //! error
    for (int i = 0; i < 5; ++i) data[i]++;
}
