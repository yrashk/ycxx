// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

#include <omp.h>

void nonconstant_hint(int& target, int runtime_hint) {
#pragma omp atomic update hint(runtime_hint) //! error
    ++target;
}

void duplicate_hint(int& target) {
#pragma omp atomic update hint(0) hint(0) //! error
    ++target;
}

void contradictory_contention_hints(int& target) {
#pragma omp atomic update hint(omp_sync_hint_uncontended | omp_sync_hint_contended) //! error
    ++target;
}

void contradictory_speculation_hints(int& target) {
#pragma omp atomic update hint(omp_sync_hint_nonspeculative + omp_sync_hint_speculative) //! error
    ++target;
}
