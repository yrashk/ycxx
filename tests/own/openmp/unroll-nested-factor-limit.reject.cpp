// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

// Each factor is permitted by OpenMP. Their product exceeds the experimental expansion limit.
void unroll_nested_factors(int* values, int rows, int columns) noexcept {
#pragma omp unroll partial(33)
    for (int row = 0; row < rows; ++row) {
#pragma omp unroll partial(33) //! error[ycxx]
        for (int column = 0; column < columns; ++column)
            values[row * columns + column] = 13 + row + column;
    }
}
