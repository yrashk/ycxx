// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

#pragma omp parallel for schedule(static) reduction(+:total) //! error
int declaration;
