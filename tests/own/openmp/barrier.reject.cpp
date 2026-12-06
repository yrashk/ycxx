// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void barrier_with_clause() noexcept {
#pragma omp barrier nowait //! error
}

int worksharing_barrier(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
#pragma omp barrier //! error
        total += i;
    }
    return total;
}

#pragma omp barrier //! error
int following_declaration;
