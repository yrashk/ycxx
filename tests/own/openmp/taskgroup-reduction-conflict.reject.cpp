// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void invalid() {
    int sum = 0;
#pragma omp taskgroup task_reduction(+: sum)
    {
#pragma omp task in_reduction(+: sum) private(sum) //! error
        sum += 2;
#pragma omp taskloop in_reduction(+: sum) firstprivate(sum) //! error
        for (int i = 0; i < 4; ++i) sum += i;
#pragma omp taskloop reduction(+: sum) in_reduction(+: sum) //! error
        for (int i = 0; i < 4; ++i) sum += i;
    }
}
