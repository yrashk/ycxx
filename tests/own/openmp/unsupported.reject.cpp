// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

#define MALFORMED_DYNAMIC_LOOP _Pragma("omp parallel for schedule(dynamic,) reduction(+:total)")

void malformed_dynamic_schedule(int bound) {
    int total = 0;
    MALFORMED_DYNAMIC_LOOP //! error
    for (int i = 0; i < bound; ++i) {
        total += i;
    }
}

void attribute(int bound) {
    int total = 0;
    [[omp::directive(parallel for schedule(static) reduction(+:total))]] //! error
    for (int i = 0; i < bound; ++i) {
        total += i;
    }
}

void plus_separator(int bound) {
    int total = 0;
#pragma omp parallel+for schedule(static) reduction(+:total) //! error
    for (int i = 0; i < bound; ++i) {
        total += i;
    }
}
