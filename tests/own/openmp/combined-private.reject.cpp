// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

int private_reduction_conflict(int bound) {
    int value = 17;
#pragma omp parallel for schedule(static) private(value) reduction(+:value) //! error
    for (int i = 0; i < bound; ++i) {
        value = i;
    }
    return value;
}

void shared_private_index(int bound, int* output) {
    int index = 19;
#pragma omp parallel for schedule(static) shared(index) private(index)
    for (index = 0; index < bound; ++index) { //! error
        output[index] = index;
    }
}
