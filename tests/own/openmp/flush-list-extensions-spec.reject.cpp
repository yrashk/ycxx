// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void unique_function() noexcept {}

void function_is_not_a_variable() noexcept {
#pragma omp flush(unique_function) //! error
}

void nonconstant_order_argument(int suffix) noexcept {
#pragma omp flush seq_cst(suffix) //! error
}
