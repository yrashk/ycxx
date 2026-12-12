// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

#include <omp.h>

void query_levels(int* default_order, int* concurrent_order) noexcept {
#pragma omp parallel
    {
#pragma omp loop
        for (int index = 0; index < 4; ++index)
            default_order[index] = omp_get_level(); //! error
#pragma omp loop order(concurrent)
        for (int index = 0; index < 4; ++index)
            concurrent_order[index] = omp_get_level(); //! error
    }
}
