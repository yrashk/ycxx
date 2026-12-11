#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    int trace[7]{};
    int at = 0;
#pragma omp fuse
    {
        for (int i = 0; i < 4; ++i) trace[at++] = i;
        for (int j = 2; j < 5; ++j) trace[at++] = 10 + j;
    }
#ifdef FUSE_GCC
    const int expected[7] = {0, 1, 2, 3, 12, 13, 14};
#else
    const int expected[7] = {0, 12, 1, 13, 2, 14, 3};
#endif
    bool ordered = at == 7;
    for (int i = 0; i < 7; ++i) ordered = ordered && trace[i] == expected[i];
    checks.check("fuse-unequal-lengths", ordered);

    int pair[8]{};
    int count = 0;
#pragma omp fuse looprange(2,2)
    {
        for (int i = 0; i < 2; ++i) pair[count++] = i;
        for (int j = 0; j < 2; ++j) pair[count++] = 10 + j;
        for (int k = 0; k < 2; ++k) pair[count++] = 20 + k;
        for (int l = 0; l < 2; ++l) pair[count++] = 30 + l;
    }
#ifdef FUSE_GCC
    const int expected_pair[8] = {0, 1, 10, 11, 20, 21, 30, 31};
#else
    const int expected_pair[8] = {0, 1, 10, 20, 11, 21, 30, 31};
#endif
    bool selected = count == 8;
    for (int i = 0; i < 8; ++i) selected = selected && pair[i] == expected_pair[i];
    checks.check("fuse-selected-range", selected);

    int strided[3]{};
    int seen = 0;
#pragma omp fuse
    {
        for (int i = 3; i < 0; ++i) strided[seen++] = 100 + i;
        for (int j = -3; j <= 3; j += 3) strided[seen++] = j;
    }
    checks.check("fuse-empty-and-strided", seen == 3 && strided[0] == -3 && strided[1] == 0 && strided[2] == 3);
    checks.report();
    return checks.passed() ? 0 : 1;
}
