// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void nested_task() {
#pragma omp parallel for simd
    for (int i = 0; i < 8; ++i) {
#pragma omp task //! error
        {}
    }
}
