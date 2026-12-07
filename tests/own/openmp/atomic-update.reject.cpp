// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental

void update_with_remainder(int& target) {
    _Pragma("omp atomic update") target %= 3; //! error
}

void update_with_plain_assignment(int& target, int value) {
    _Pragma("omp atomic update") target = value; //! error
}
