// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void conflicts(int n) {
    double value = 0;
#pragma omp simd private(value) lastprivate(value) //! error
    for (int i = 0; i < n; ++i) value = i;
#pragma omp simd reduction(+:value) lastprivate(value) //! error
    for (int i = 0; i < n; ++i) value += i;
#pragma omp simd private(n) //! error
    for (int i = 0; i < n; ++i) value += i;
}
