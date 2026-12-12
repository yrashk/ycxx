// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void yield_inside_concurrent_loop(int* values) noexcept {
#pragma omp parallel
    {
#pragma omp loop order(concurrent)
        for (int index = 0; index < 4; ++index) {
#pragma omp taskyield //! error
            values[index] += index + 1;
        }
    }
}

void critical_inside_concurrent_loop(int* values) noexcept {
#pragma omp parallel
    {
#pragma omp loop order(concurrent)
        for (int index = 0; index < 4; ++index) {
#pragma omp critical(loop_probe_name) //! error
            {
                values[index] += index + 1;
            }
        }
    }
}
