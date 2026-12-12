// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

int explicit_shared_index(int bound) {
    int index = 17;
    int total = 0;
#pragma omp parallel for schedule(static) shared(index) reduction(+:total)
    for (index = 0; index < bound; ++index) { //! error
        total += index;
    }
    return total;
}

void explicit_reduction_index(int bound, int* slots) {
    int index = 17;
#pragma omp parallel for schedule(static) reduction(+:index)
    for (index = 0; index < bound; ++index) { //! error
        slots[index] = index;
    }
}
