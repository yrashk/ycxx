#include <omp.h>

int bare_final_state() {
    int result = 0;
#pragma omp taskloop final shared(result) //! error
    for (int i = 0; i < 1; ++i) {
        result = omp_in_final();
    }
    return result;
}
