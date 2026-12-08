// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: parallel-floating-values parallel-floating-storage parallel-floating-originals
// CHECKS: combined-floating-values combined-floating-storage combined-floating-originals

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    // A singleton makes even an erroneous write to an enclosing object race-free.
    omp_set_num_threads(1);
    float parallel_float = 2.5f;
    double parallel_double = 4.25;
    float* parallel_float_address = &parallel_float;
    double* parallel_double_address = &parallel_double;
    float observed_float = 0.0f;
    double observed_double = 0.0;
    bool separate_parallel = false;
#pragma omp parallel private(parallel_float, parallel_double)
    {
        parallel_float = 8.5f;
        parallel_double = 11.25;
        observed_float = parallel_float;
        observed_double = parallel_double;
        separate_parallel = &parallel_float != parallel_float_address &&
                            &parallel_double != parallel_double_address && omp_get_level() == 1;
    }
    checks.check("parallel-floating-values", observed_float == 8.5f && observed_double == 11.25);
    checks.check("parallel-floating-storage", separate_parallel);
    checks.check("parallel-floating-originals", parallel_float == 2.5f && parallel_double == 4.25);

    float combined_float = 6.25f;
    double combined_double = 8.5;
    float* combined_float_address = &combined_float;
    double* combined_double_address = &combined_double;
    float combined_floats[4] = {};
    double combined_doubles[4] = {};
    bool separate_combined[4] = {};
#pragma omp parallel for schedule(static) private(combined_float, combined_double)
    for (int i = 0; i < 4; ++i) {
        combined_float = 12.5f + 0.25f * i;
        combined_double = 19.25 + 0.5 * i;
        combined_floats[i] = combined_float;
        combined_doubles[i] = combined_double;
        separate_combined[i] = &combined_float != combined_float_address &&
                               &combined_double != combined_double_address && omp_get_level() == 1;
    }
    bool combined_values = true;
    bool combined_storage = true;
    for (int i = 0; i < 4; ++i) {
        combined_values = combined_values && combined_floats[i] == 12.5f + 0.25f * i &&
                          combined_doubles[i] == 19.25 + 0.5 * i;
        combined_storage = combined_storage && separate_combined[i];
    }
    checks.check("combined-floating-values", combined_values);
    checks.check("combined-floating-storage", combined_storage);
    checks.check("combined-floating-originals", combined_float == 6.25f && combined_double == 8.5);
    checks.report();
    return checks.passed() ? 0 : 1;
}
