// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// MATCH: taskloop lastprivate variable cannot also be shared or private

void shared_or_private_result(int first, int second) {
#pragma omp taskloop shared(first) lastprivate(first) //! error
    for (int i = 0; i < 3; ++i) {
        first = i;
    }
#pragma omp taskloop lastprivate(second) private(second) //! error
    for (int i = 0; i < 3; ++i) {
        second = i;
    }
}
