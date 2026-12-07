#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<2> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    int first = 2;
    int second = 3;
    int third = 5;
    int fourth = 7;
#pragma omp parallel
    {
#pragma omp sections
        {
            first += 11;
            first *= 2;
#pragma omp section
            second *= 5;
            second -= 1;
        }
    }

#pragma omp parallel sections
    {
        third += 4;
        third *= 3;
#pragma omp section
        fourth += 2;
        fourth *= 4;
    }

    checks.check("sections-unbraced-standalone-sequences", first == 26 && second == 14);
    checks.check("sections-unbraced-combined-sequences", third == 27 && fourth == 36);
    checks.report();
    return checks.passed() ? 0 : 1;
}
