// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// MATCH: OpenMP 6.1 has no implicit subtraction reduction

// OpenMP 6.1 Table 8.1 omits the previously deprecated reduction identifier.
// https://www.openmp.org/spec-html/6.1/openmpse41.html#implicitly-declared-openmp-reduction-identifiers

void combined_subtraction() noexcept {
    int value = 13;
#pragma omp parallel for schedule(static, 1) reduction(-:value) //! error
    for (int index = 0; index < 4; ++index)
        value -= index + 5;
}

void standalone_subtraction() noexcept {
    int value = 17;
#pragma omp parallel
    {
#pragma omp for reduction(-:value) //! error
        for (int index = 0; index < 4; ++index)
            value -= index + 7;
    }
}

void generic_subtraction() noexcept {
    int value = 19;
#pragma omp parallel
    {
#pragma omp loop bind(parallel) reduction(-:value) //! error
        for (int index = 0; index < 4; ++index)
            value -= index + 9;
    }
}
