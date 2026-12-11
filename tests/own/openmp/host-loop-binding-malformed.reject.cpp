// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void no_teams() {
#pragma omp loop bind(teams) //! error
    for (int i = 0; i < 4; ++i) {}
}

void bad_binding() {
#pragma omp loop bind(team) //! error
    for (int i = 0; i < 4; ++i) {}
#pragma omp loop bind(thread) bind(parallel) //! error
    for (int i = 0; i < 4; ++i) {}
}
