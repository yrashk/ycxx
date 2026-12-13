// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void invalid_tiles() {
#pragma omp tile sizes(2,0) //! error
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column) {}
#pragma omp tile sizes(2,2) //! error
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < row; ++column) {}
#pragma omp tile sizes(2,2) //! error
    for (int row = 0; row < 4; ++row) {
        int other = row;
        for (int column = 0; column < 4; ++column) { (void)other; }
    }
}
