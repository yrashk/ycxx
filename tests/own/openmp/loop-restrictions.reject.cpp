// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void noncanonical(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i + 1 < bound; ++i) { //! error
        total += i;
    }
}

void escape(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        if (i == 1)
            return; //! error
        total += i;
    }
}

void modify_induction_variable(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        total += i;
        i += 1; //! error
    }
}

void modify_loop_bound(int bound) {
    int total = 0;
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        total += i;
        --bound; //! error
    }
}
