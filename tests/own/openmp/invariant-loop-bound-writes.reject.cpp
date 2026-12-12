// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

// The experimental compiler diagnoses direct writes to any input of the loop bound.
void write_left_input(int left, int middle, int right) {
#pragma omp parallel for schedule(static)
    for (int i = 0; i < (left + (middle - right)); ++i) {
        ++left; //! error
    }
}

void write_middle_input(int left, int middle, int right) {
#pragma omp parallel for schedule(static, 2)
    for (int i = 1; i <= ((left + middle) - right); ++i) {
        middle += 1; //! error
    }
}

void write_right_input(int left, int middle, int right) {
#pragma omp for schedule(static, 1)
    for (int i = 1; i != ((left + middle) - right); ++i) {
        --right; //! error
    }
}
