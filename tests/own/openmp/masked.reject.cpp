// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void duplicate_filter(int& value) {
#pragma omp masked filter(0) filter(0) //! error
    {
        ++value;
    }
}
