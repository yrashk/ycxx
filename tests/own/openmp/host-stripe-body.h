#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    int observed[7]{};
    int at = 0;
#pragma omp stripe sizes(3)
    for (int i = -3; i < 10; i += 2) observed[at++] = i;
#if defined(STRIPE_GCC) || defined(STRIPE_CLANG)
    const int expected[7] = {-3, -1, 1, 3, 5, 7, 9};
#else
    const int expected[7] = {-3, 3, 9, -1, 5, 1, 7};
#endif
    bool ordered = at == 7;
    for (int i = 0; i < 7; ++i) ordered = ordered && observed[i] == expected[i];
    checks.check("stripe-strided-order", ordered);

    int grid[20]{};
    int count = 0;
#pragma omp stripe sizes(2,3)
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 5; ++column)
            grid[count++] = 10 * row + column;
    bool grouped = count == 20;
#if defined(STRIPE_GCC)
    const int expected_grid[20] = {0, 1, 2, 3, 4, 10, 11, 12, 13, 14, 20, 21, 22, 23, 24, 30, 31, 32, 33, 34};
#elif defined(STRIPE_CLANG)
    const int expected_grid[20] = {0, 1, 2, 10, 11, 12, 3, 4, 13, 14, 20, 21, 22, 30, 31, 32, 23, 24, 33, 34};
#else
    const int expected_grid[20] = {0, 3, 20, 23, 1, 4, 21, 24, 2, 22, 10, 13, 30, 33, 11, 14, 31, 34, 12, 32};
#endif
    for (int i = 0; i < 20; ++i) grouped = grouped && grid[i] == expected_grid[i];
    checks.check("stripe-rectangular-order", grouped);

    int sum = 0;
#pragma omp stripe sizes(8)
    for (int row = 1; row < 4; ++row) sum += row;
#pragma omp stripe sizes(2,3)
    for (int row = 3; row < 4; ++row)
        for (int column = 0; column < 0; ++column) ++sum;
    checks.check("stripe-small-and-empty", sum == 6);
    checks.report();
    return checks.passed() ? 0 : 1;
}
