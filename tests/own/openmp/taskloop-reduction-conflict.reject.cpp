// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void overlapping_clauses(int sum) {
#pragma omp taskloop reduction(+: sum) firstprivate(sum) //! error
    for (int i = 0; i < 4; ++i) {
        sum += i;
    }
#pragma omp taskloop shared(sum) reduction(+: sum) //! error
    for (int i = 0; i < 4; ++i) {
        sum += i;
    }
}
