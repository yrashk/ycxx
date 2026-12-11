// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void shared_original(int& shared) {
#pragma omp parallel shared(shared)
    {
#pragma omp single copyprivate(shared) //! error
        { ++shared; }
    }
}

void nowait_broadcast() {
#pragma omp parallel
    {
        int value;
#pragma omp single nowait copyprivate(value) //! error
        { value = 1; }
    }
}
