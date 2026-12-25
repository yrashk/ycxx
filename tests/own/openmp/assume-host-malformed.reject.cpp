// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid_clauses(int condition) {
#pragma omp assume no_openmp_constructs(condition) //! error
    {}
#pragma omp assume no_openmp_routines() //! error
    {}
#pragma omp assume no_parallelism no_parallelism //! error
    {}
#pragma omp assume no_openmp //! error
}
