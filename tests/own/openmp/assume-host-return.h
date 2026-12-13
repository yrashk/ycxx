int assumed_return() {
#pragma omp assume no_openmp_constructs
    { return 7; } //! error
}
