// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void duplicate_default() {
#pragma omp parallel default(shared) default(shared) //! error
    {}
}

void missing_default_behavior() {
#pragma omp parallel default() //! error
    {}
}

void extra_default_behavior() {
#pragma omp parallel default(shared, shared) //! error
    {}
}
