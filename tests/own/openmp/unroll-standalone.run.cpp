// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: unroll-bare-order unroll-full-order unroll-full-single unroll-partial-empty unroll-partial-short unroll-partial-remainder unroll-partial-default-factor

#include "../coverage-checks.h"

void observe_iteration(int index, int& count, int* history) noexcept {
    if (count < 12)
        history[count] = index;
    ++count;
}

bool same_iterations(const int* history, int count, int first, int last) noexcept {
    if (count != last - first)
        return false;
    for (int offset = 0; offset < count; ++offset) {
        if (history[offset] != first + offset)
            return false;
    }
    return true;
}

bool bare_unroll(int bound) noexcept {
    int history[12]{};
    int count = 0;
#pragma omp unroll
    for (int index = 3; index < bound; ++index)
        observe_iteration(index, count, history);
    return same_iterations(history, count, 3, bound);
}

bool partial_unroll(int bound) noexcept {
    int history[12]{};
    int count = 0;
#pragma omp unroll partial(4)
    for (int index = 2; index < bound; ++index)
        observe_iteration(index, count, history);
    return same_iterations(history, count, 2, bound);
}

bool unfixed_factor(int bound) noexcept {
    int history[12]{};
    int count = 0;
#pragma omp unroll partial
    for (int index = 2; index < bound; ++index)
        observe_iteration(index, count, history);
    return same_iterations(history, count, 2, bound);
}

int main() {
    ycxx_test::Checks<7> checks;
    checks.check("unroll-bare-order", bare_unroll(8));

    int full[12]{};
    int count = 0;
#pragma omp unroll full
    for (int index = 4; index < 8; ++index)
        observe_iteration(index, count, full);
    checks.check("unroll-full-order", same_iterations(full, count, 4, 8));

    count = 0;
#pragma omp unroll full
    for (int index = 9; index < 10; ++index)
        observe_iteration(index, count, full);
    checks.check("unroll-full-single", same_iterations(full, count, 9, 10));

    checks.check("unroll-partial-empty", partial_unroll(2));
    checks.check("unroll-partial-short", partial_unroll(5));
    checks.check("unroll-partial-remainder", partial_unroll(11));
    checks.check("unroll-partial-default-factor", unfixed_factor(9));
    checks.report();
    return checks.passed() ? 0 : 1;
}
