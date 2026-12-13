// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

void unique_function() noexcept {}

void flush_function_name() noexcept {
#pragma omp flush(unique_function)
}
