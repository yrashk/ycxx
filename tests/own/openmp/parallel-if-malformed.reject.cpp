// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid_conditions() {
#pragma omp parallel if(task: 0) //! error
    {}
#pragma omp parallel if(0) if(1) //! error
    {}
#pragma omp parallel sections if(parallel:) //! error
    {
#pragma omp section
        {}
    }
}
