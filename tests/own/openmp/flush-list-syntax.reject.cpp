// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void empty_list() noexcept {
#pragma omp flush() //! error
}

void unknown_name() noexcept {
#pragma omp flush(missing_value) //! error
}

void trailing_comma(int value) noexcept {
#pragma omp flush(value,) //! error
}

void list_before_memory_order(int value) noexcept {
#pragma omp flush(value) seq_cst //! error
}
