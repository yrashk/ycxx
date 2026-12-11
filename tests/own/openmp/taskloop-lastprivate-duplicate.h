inline int repeated_taskloop_result() {
    int value = 19;
#pragma omp parallel num_threads(1)
#pragma omp single
    {
#pragma omp taskloop num_tasks(3) lastprivate(value, value) //! error
        for (int i = 0; i < 4; ++i) {
            value = 31 + i;
        }
    }
    return value;
}
