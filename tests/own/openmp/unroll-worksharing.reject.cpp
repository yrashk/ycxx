// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void bare_has_no_output_loop(int* output, int bound) noexcept {
#pragma omp parallel for schedule(static, 1)
#pragma omp unroll //! error
    for (int index = 1; index < bound; ++index)
        output[index] = index + 2;
}

void full_has_no_output_loop(int* output) noexcept {
#pragma omp parallel for schedule(static, 1)
#pragma omp unroll full //! error
    for (int index = 1; index < 5; ++index)
        output[index] = index + 2;
}
