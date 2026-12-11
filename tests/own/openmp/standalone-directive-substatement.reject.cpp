// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// MATCH: a standalone OpenMP directive cannot be an immediate substatement

void flush_as_if_body(bool enabled) noexcept {
    int value = 1;
    if (enabled)
#pragma omp flush(value) //! error
        value = 2;
}

void flush_as_else_body(bool enabled) noexcept {
    int value = 1;
    if (enabled) {
        value = 2;
    } else
#pragma omp flush(value) //! error
        value = 3;
}

void barrier_as_loop_body() noexcept {
    for (int step = 0; step < 1; ++step)
#pragma omp barrier //! error
        (void)0;
}

void taskwait_as_labeled_statement(bool jump) noexcept {
    if (jump)
        goto resume;
resume:
#pragma omp taskwait //! error
    ;
}

void taskyield_as_case_statement(int choice) noexcept {
    switch (choice) {
    case 2:
#pragma omp taskyield //! error
        break;
    default:
        break;
    }
}
