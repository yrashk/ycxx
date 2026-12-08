// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid_conditions(int* values) {
#pragma omp taskloop if() //! error
    for (int i = 0; i < 4; ++i) {
        values[i] = i;
    }
#pragma omp taskloop if(true) if(false) //! error
    for (int i = 0; i < 4; ++i) {
        values[i] = i;
    }
#pragma omp taskloop final(1 == ) //! error
    for (int i = 0; i < 4; ++i) {
        values[i] = i;
    }
}
