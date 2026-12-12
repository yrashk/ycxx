// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: for-unsigned-and-identity for-unsigned-or-identity for-unsigned-xor-identity for-char-and-identity for-char-or-identity for-unsigned-high-bits for-char-logical-normalizes for-bit-logical-completion

#include <limits.h>
#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    unsigned and_value = 0xC00000F3u;
    unsigned or_value = 0x40000010u;
    unsigned xor_value = 0xC0000040u;
    unsigned and_identity = 0u;
    unsigned or_identity = 9u;
    unsigned xor_identity = 9u;
    char all = 18;
    char any = 24;
    char all_identity = 99;
    char any_identity = 99;
    bool visible[3]{};
#pragma omp parallel
    {
#pragma omp for schedule(static, 1) reduction(&:and_value)
        for (int index = 4; index < 5; ++index) {
            and_identity = and_value;
            and_value &= 0xA00000F1u + index;
        }
        bool complete = and_value == 0x800000F1u;

#pragma omp for schedule(static, 1) reduction(|:or_value)
        for (int index = 4; index < 5; ++index) {
            or_identity = or_value;
            or_value |= 0x80000000u | (index - 1);
        }
        complete = (or_value == 0xC0000013u) && complete;

#pragma omp for schedule(static, 1) reduction(^:xor_value)
        for (int index = 4; index < 5; ++index) {
            xor_identity = xor_value;
            xor_value ^= 0x80000000u | (index - 1);
        }
        complete = (xor_value == 0x40000043u) && complete;

#pragma omp for schedule(static, 1) reduction(&&:all)
        for (int index = 4; index < 5; ++index) {
            all_identity = all;
            all = all && index == 4;
        }
        complete = (all == 1) && complete;

#pragma omp for schedule(static, 1) reduction(||:any)
        for (int index = 4; index < 5; ++index) {
            any_identity = any;
            any = any || index < 4;
        }
        complete = (any == 1) && complete;

        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3)
            visible[rank] = complete && omp_get_num_threads() == team;
    }

    bool all_visible = true;
    for (int rank = 0; rank < team; ++rank)
        all_visible = all_visible && visible[rank];
    checks.check("for-unsigned-and-identity", and_identity == UINT_MAX);
    checks.check("for-unsigned-or-identity", or_identity == 0u);
    checks.check("for-unsigned-xor-identity", xor_identity == 0u);
    checks.check("for-char-and-identity", all_identity == 1);
    checks.check("for-char-or-identity", any_identity == 0);
    checks.check("for-unsigned-high-bits", and_value == 0x800000F1u &&
                 or_value == 0xC0000013u && xor_value == 0x40000043u);
    checks.check("for-char-logical-normalizes", all == 1 && any == 1);
    checks.check("for-bit-logical-completion", all_visible);
    checks.report();
    return checks.passed() ? 0 : 1;
}
