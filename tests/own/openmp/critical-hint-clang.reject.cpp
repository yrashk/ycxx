// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang

#include <omp.h>

void unnamed_with_none_hint(int& value) {
#pragma omp critical hint(omp_sync_hint_none) //! error
    {
        value += 7;
    }
}
