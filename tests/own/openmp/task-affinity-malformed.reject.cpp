// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void malformed_affinity(int value, int* array, double wrong_length) {
#pragma omp task affinity() //! error
    {}
#pragma omp task affinity(value[0:1]) //! error
    {}
#pragma omp task affinity(array[0:wrong_length]) //! error
    {}
#pragma omp task affinity(array, ) //! error
    {}
}
