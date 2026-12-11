// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void modifying_stride(int stride, int bound) {
#pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < bound; i += stride) {
        ++stride; //! error
    }
}
