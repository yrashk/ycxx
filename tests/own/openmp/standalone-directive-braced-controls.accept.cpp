// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void braced_standalone_directives(bool enabled, int choice) noexcept {
    int value = 1;
    if (enabled) {
#pragma omp flush(value)
    } else {
#pragma omp flush(value)
    }

    for (int step = 0; step < 1; ++step) {
#pragma omp barrier
    }

    if (choice != 0)
        goto resume;
resume:
    {
#pragma omp taskwait
    }

    switch (choice) {
    case 2: {
#pragma omp taskyield
        break;
    }
    default:
        break;
    }
}
