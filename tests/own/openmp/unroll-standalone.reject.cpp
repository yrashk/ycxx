// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void conflicting_clauses(int* output) noexcept {
#pragma omp unroll full partial(4) //! error
    for (int index = 1; index < 5; ++index)
        output[index] = index + 3;
}

void nonpositive_partial_factor(int* output) noexcept {
#pragma omp unroll partial(0) //! error
    for (int index = 1; index < 5; ++index)
        output[index] = index + 3;
}

void full_requires_constant_trip_count(int* output, int bound) noexcept {
#pragma omp unroll full //! error
    for (int index = 1; index < bound; ++index)
        output[index] = index + 3;
}

void noncanonical_association(int& remaining) noexcept {
#pragma omp unroll
    while (remaining > 0) //! error
        --remaining;
}
