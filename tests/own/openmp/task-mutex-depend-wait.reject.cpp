// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

void wait_for_mutex(int& value) {
#pragma omp taskwait depend(mutexinoutset: value) //! error
}
