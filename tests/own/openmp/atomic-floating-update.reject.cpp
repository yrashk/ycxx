// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void plain_assignment(double& target, double replacement) {
    _Pragma("omp atomic update") target = replacement; //! error
}

void different_update_locations() {
    float slots[2] = {1.0f, 2.0f};
    _Pragma("omp atomic update") slots[0] = slots[1] + 0.5f; //! error
}
