// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void yield_with_operand() noexcept {
#pragma omp taskyield(undeclared_name) //! error
}
