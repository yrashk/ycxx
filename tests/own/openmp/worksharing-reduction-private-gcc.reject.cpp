// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc

int orphaned_private_original(int bound) {
    int total = 5;
#pragma omp for schedule(static) reduction(+:total) //! error
    for (int i = 0; i < bound; ++i) {
        total += i + 1;
    }
    return total;
}

void block_local_private_original(int bound) {
#pragma omp parallel
    {
        int total = 7;
#pragma omp for schedule(static) reduction(+:total) //! error
        for (int i = 0; i < bound; ++i) {
            total += i + 1;
        }
    }
}

void explicitly_parallel_private_original(int bound) {
    int total = 0;
#pragma omp parallel private(total)
    {
        total = 11;
#pragma omp for schedule(static) reduction(+:total) //! error
        for (int i = 0; i < bound; ++i) {
            total += i + 1;
        }
    }
}
