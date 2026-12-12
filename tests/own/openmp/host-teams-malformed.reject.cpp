// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void malformed() {
#pragma omp teams num_teams(0) //! error
    {}
#pragma omp teams thread_limit(2) thread_limit(4) //! error
    {}
#pragma omp parallel
    {
#pragma omp teams //! error
        {}
    }
}
