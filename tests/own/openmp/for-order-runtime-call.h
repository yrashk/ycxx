#include <omp.h>

void query_levels(int* combined, int* workshare) {
#pragma omp parallel for order(concurrent)
    for (int i = 0; i < 4; ++i) {
        combined[i] = omp_get_level(); //! error
    }
#pragma omp parallel
    {
#pragma omp for order(concurrent)
        for (int i = 0; i < 4; ++i) {
            workshare[i] = omp_get_level(); //! error
        }
    }
}
