// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

void yield_with_ignored_tokens() noexcept {
#pragma omp taskyield(undeclared_name) //! warning
}
