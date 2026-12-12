// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// MATCH: subtraction reduction is deprecated in OpenMP 5.2

// OpenMP 5.2 Table 5.1 marks the legacy reduction identifier as deprecated.
// https://www.openmp.org/spec-html/5.2/openmpsu47.html#implicitly-declared-openmp-reduction-identifiers

void combined_subtraction() noexcept {
    int value = 13;
#pragma omp parallel for schedule(static, 1) reduction(-:value) //! warning
    for (int index = 0; index < 4; ++index)
        value -= index + 5;
}

void standalone_subtraction() noexcept {
    int value = 17;
#pragma omp parallel
    {
#pragma omp for reduction(-:value) //! warning
        for (int index = 0; index < 4; ++index)
            value -= index + 7;
    }
}

void generic_subtraction() noexcept {
    int value = 19;
#pragma omp parallel
    {
#pragma omp loop bind(parallel) reduction(-:value) //! warning
        for (int index = 0; index < 4; ++index)
            value -= index + 9;
    }
}
