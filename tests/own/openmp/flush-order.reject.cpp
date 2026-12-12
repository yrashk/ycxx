// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void forbidden_relaxed() noexcept {
#pragma omp flush relaxed //! error
}

void contradictory_orders() noexcept {
#pragma omp flush acquire release //! error
}

void repeated_order() noexcept {
#pragma omp flush seq_cst seq_cst //! error
}
