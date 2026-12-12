// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: loop-unsigned-and-high-bits loop-unsigned-or-high-bits loop-unsigned-xor-high-bits loop-char-logical-results loop-empty-bit-reductions-preserve-originals loop-bit-logical-completion

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    unsigned and_inputs[3]{0xE00000FFu, 0xC00000F7u, 0xA000005Fu};
    unsigned or_inputs[3]{0x80000001u, 0x40000002u, 0x00000110u};
    unsigned xor_inputs[3]{0xC0000120u, 0x40000102u, 0x80000021u};
    unsigned and_value = 0xF00000FFu;
    unsigned or_value = 0x00000004u;
    unsigned xor_value = 0x80000004u;
    unsigned empty_and = 0x800000A1u;
    unsigned empty_or = 0x40000073u;
    unsigned empty_xor = 0xC0000050u;
    char all = 18;
    char any = 0;
    int empty_bound = 0;
    bool visible[3]{};
#pragma omp parallel
    {
#pragma omp loop bind(parallel) reduction(&:and_value)
        for (int index = 0; index < 3; ++index)
            and_value &= and_inputs[index];
        bool complete = and_value == 0x80000057u;

#pragma omp loop bind(parallel) reduction(|:or_value)
        for (int index = 0; index < 3; ++index)
            or_value |= or_inputs[index];
        complete = (or_value == 0xC0000117u) && complete;

#pragma omp loop bind(parallel) reduction(^:xor_value)
        for (int index = 0; index < 3; ++index)
            xor_value ^= xor_inputs[index];
        complete = (xor_value == 0x80000007u) && complete;

#pragma omp loop bind(parallel) reduction(&&:all)
        for (int index = 0; index < 5; ++index)
            all = all && index != 3;
        complete = (all == 0) && complete;

#pragma omp loop bind(parallel) order(concurrent) reduction(||:any)
        for (int index = 0; index < 5; ++index)
            any = any || index == 3;
        complete = (any == 1) && complete;

#pragma omp loop bind(parallel) reduction(&:empty_and)
        for (int index = 0; index < empty_bound; ++index)
            empty_and &= index;
        complete = (empty_and == 0x800000A1u) && complete;

#pragma omp loop bind(parallel) reduction(|:empty_or)
        for (int index = 0; index < empty_bound; ++index)
            empty_or |= index;
        complete = (empty_or == 0x40000073u) && complete;

#pragma omp loop bind(parallel) reduction(^:empty_xor)
        for (int index = 0; index < empty_bound; ++index)
            empty_xor ^= index;
        complete = (empty_xor == 0xC0000050u) && complete;

        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 3)
            visible[rank] = complete && omp_get_num_threads() == team;
    }

    bool all_visible = true;
    for (int rank = 0; rank < team; ++rank)
        all_visible = all_visible && visible[rank];
    checks.check("loop-unsigned-and-high-bits", and_value == 0x80000057u);
    checks.check("loop-unsigned-or-high-bits", or_value == 0xC0000117u);
    checks.check("loop-unsigned-xor-high-bits", xor_value == 0x80000007u);
    checks.check("loop-char-logical-results", all == 0 && any == 1);
    checks.check("loop-empty-bit-reductions-preserve-originals",
                 empty_and == 0x800000A1u && empty_or == 0x40000073u && empty_xor == 0xC0000050u);
    checks.check("loop-bit-logical-completion", all_visible);
    checks.report();
    return checks.passed() ? 0 : 1;
}
