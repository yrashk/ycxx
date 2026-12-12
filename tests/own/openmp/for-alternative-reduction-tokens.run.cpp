// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: for-reduction-bitand-token for-reduction-bitor-token for-reduction-xor-token for-reduction-and-token for-reduction-or-token

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    omp_set_num_threads(limit < 3 ? limit : 3);

    unsigned intersection = 0xFFFFFFFFu;
    unsigned combined = 0x11u;
    unsigned toggled = 0x80000002u;
    char all_present = 6;
    char any_present = 0;
#pragma omp parallel
    {
#pragma omp for schedule(static, 1) reduction(bitand:intersection)
        for (int index = 0; index < 3; ++index)
            intersection &= ~(1u << (29 + index));

#pragma omp for schedule(static, 1) reduction(bitor:combined)
        for (int index = 0; index < 3; ++index)
            combined |= 1u << (29 + index);

#pragma omp for schedule(static, 1) reduction(xor:toggled)
        for (int index = 0; index < 3; ++index)
            toggled ^= 1u << (29 + index);

#pragma omp for schedule(static, 1) reduction(and:all_present)
        for (int index = 0; index < 3; ++index)
            all_present = all_present && index < 3;

#pragma omp for schedule(static, 1) reduction(or:any_present)
        for (int index = 0; index < 3; ++index)
            any_present = any_present || index == 2;
    }

    checks.check("for-reduction-bitand-token", intersection == 0x1FFFFFFFu);
    checks.check("for-reduction-bitor-token", combined == 0xE0000011u);
    checks.check("for-reduction-xor-token", toggled == 0x60000002u);
    checks.check("for-reduction-and-token", all_present == 1);
    checks.check("for-reduction-or-token", any_present == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
