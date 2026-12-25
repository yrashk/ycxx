bool check_simd_nested_task() {
    int visits[6]{};
#pragma omp parallel num_threads(2)
#pragma omp single
    {
#pragma omp taskloop simd num_tasks(2) shared(visits)
        for (int i = 0; i < 6; ++i) {
#pragma omp task shared(visits) firstprivate(i) //! error
            visits[i] += i + 1;
        }
    }
    bool completed = true;
    for (int i = 0; i < 6; ++i) completed = completed && visits[i] == i + 1;
    return completed;
}
