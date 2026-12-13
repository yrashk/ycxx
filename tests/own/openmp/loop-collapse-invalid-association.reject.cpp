// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void missing_second_axis(int* values) noexcept {
#pragma omp parallel
    {
#pragma omp loop collapse(2) //! error[ycxx]
        //! error[gcc]@+2
        //! error[clang]@+1
        for (int x = 0; x < 4; ++x) values[x] = x;
    }
}

void unrelated_lastprivate(int* values) noexcept {
    int unrelated = -1;
#pragma omp parallel
    {
#pragma omp loop collapse(2) lastprivate(unrelated) //! error
        for (int x = 0; x < 4; ++x)
            for (int y = 0; y < 3; ++y)
                values[3 * x + y] = x + y;
    }
}
