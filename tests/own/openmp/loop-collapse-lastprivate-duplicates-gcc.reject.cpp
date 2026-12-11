// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// MATCH: lastprivate

void duplicate_item(int* visits) noexcept {
    int x = -61;
    int y = -73;
#pragma omp parallel
    {
#pragma omp loop collapse(2) lastprivate(x, x) //! error
        for (x = -3; x < 2; ++x) {
            for (y = 4; y <= 6; ++y)
                ++visits[3 * (x + 3) + y - 4];
        }
    }
}

void duplicate_clause(int* visits) noexcept {
    int x = -62;
    int y = -74;
#pragma omp parallel
    {
#pragma omp loop collapse(2) lastprivate(x) lastprivate(x) //! error
        for (x = -3; x < 2; ++x) {
            for (y = 4; y <= 6; ++y)
                ++visits[3 * (x + 3) + y - 4];
        }
    }
}
