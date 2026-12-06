// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

int zero_chunk(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static, 0) reduction(+:total) //! error
    for (int i = 0; i < bound; ++i)
        total += i;
    return total;
}

int nonliteral_chunk(int bound, int chunk) {
    int total = 0;
#pragma omp parallel for schedule(static, chunk) reduction(+:total) //! error
    for (int i = 0; i < bound; ++i)
        total += i;
    return total;
}

int extra_chunk_argument(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static, 2, 3) reduction(+:total) //! error
    for (int i = 0; i < bound; ++i)
        total += i;
    return total;
}
