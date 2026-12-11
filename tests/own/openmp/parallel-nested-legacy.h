#include <limits.h>
#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    omp_set_max_active_levels(3);
    omp_set_nested(0);
    checks.check("legacy-nested-disable", omp_get_max_active_levels() == 1);
    omp_set_nested(1);
#ifdef YCXX_TEST_GCC_NESTED
    const int enabled_level = 255;
    const int reset_level = 255;
#else
    const int enabled_level = INT_MAX;
    const int reset_level = 7;
#endif
    checks.check("legacy-nested-enable", omp_get_max_active_levels() == enabled_level);
    omp_set_max_active_levels(7);
    omp_set_nested(1);
    checks.check("legacy-nested-existing-level", omp_get_max_active_levels() == reset_level);
    checks.report();
    return checks.passed() ? 0 : 1;
}
