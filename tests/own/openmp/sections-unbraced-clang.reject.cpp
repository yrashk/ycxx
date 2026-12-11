// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// MATCH: a Clang-compatible OpenMP section has one statement

void marked_standalone(int* values) noexcept {
#pragma omp parallel
    {
#pragma omp sections
        {
            values[0] = 2;
#pragma omp section
            values[1] = 5;
            values[1] += 7; //! error
        }
    }
}

void unmarked_combined(int* values) noexcept {
#pragma omp parallel sections
    {
        values[0] = 2;
        values[0] += 3; //! error
#pragma omp section
        values[1] = 5;
    }
}
