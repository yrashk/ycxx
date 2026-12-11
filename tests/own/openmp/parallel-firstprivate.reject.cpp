// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void private_and_firstprivate() noexcept {
    int value = 4;
#pragma omp parallel private(value) firstprivate(value) //! error
    {
        value = 21;
    }
}

void shared_and_firstprivate() noexcept {
    double value = 1.5;
#pragma omp parallel firstprivate(value) shared(value) //! error
    {
        double local = value;
        (void)local;
    }
}
