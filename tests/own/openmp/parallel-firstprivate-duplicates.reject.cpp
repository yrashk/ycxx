// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void same_item_in_one_list() noexcept {
    int value = 37;
#pragma omp parallel firstprivate(value, value) //! error
    {
        value += 1;
    }
}

void same_item_across_two_lists() noexcept {
    int value = 53;
#pragma omp parallel firstprivate(value) firstprivate(value) //! error
    {
        value += 1;
    }
}
