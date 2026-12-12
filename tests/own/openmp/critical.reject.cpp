// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec

#include <omp.h>

void same_name_nesting(int& value) {
#pragma omp critical(nested_critical_fixture)
    {
#pragma omp critical(nested_critical_fixture) //! error
        {
            ++value;
        }
    }
}

void unnamed_nonzero_hint(int& value) {
#pragma omp critical hint(omp_sync_hint_contended) //! error
    {
        ++value;
    }
}
