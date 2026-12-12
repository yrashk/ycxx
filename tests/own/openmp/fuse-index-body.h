#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<3> checks;
    int shared = 99;
    int trace[5]{};
    int position = 0;
#pragma omp fuse
    {
        for (shared = 0; shared < 4; ++shared) trace[position++] = shared;
        for (shared = 10; shared < 11; ++shared) trace[position++] = shared;
    }
#ifdef FUSE_INDEX_GCC
    const int shared_expected[5] = {0, 1, 2, 3, 10};
#else
    const int shared_expected[5] = {0, 10, 1, 2, 3};
#endif
#ifdef FUSE_INDEX_CLANG
    bool shared_ok = shared == 3;
#else
    bool shared_ok = shared == 11;
#endif
    shared_ok = shared_ok && position == 5;
    for (int i = 0; i < 5; ++i) shared_ok = shared_ok && trace[i] == shared_expected[i];
    checks.check("fuse-predeclared-shared-index", shared_ok);

    int outer = 99;
    int affected = 99;
    position = 0;
#pragma omp fuse apply(fused:unroll) looprange(2,2)
    {
        for (outer = 0; outer < 2; ++outer) trace[position++] = outer;
        for (affected = 10; affected < 12; ++affected) trace[position++] = affected;
        for (affected = 20; affected < 21; ++affected) trace[position++] = affected;
    }
#if defined(FUSE_INDEX_GCC)
    const int apply_expected[5] = {0, 1, 10, 11, 20};
    bool applied = outer == 2 && affected == 21;
#elif defined(FUSE_INDEX_CLANG)
    const int apply_expected[5] = {0, 10, 20, 1, 11};
    bool applied = outer == 1 && affected == 11;
#else
    const int apply_expected[5] = {0, 1, 10, 20, 11};
    bool applied = outer == 2 && affected == 21;
#endif
    applied = applied && position == 5;
    for (int i = 0; i < 5; ++i) applied = applied && trace[i] == apply_expected[i];
    checks.check("fuse-apply-and-looprange", applied);

    int empty = 100;
    int nonempty = 200;
    int visited = 0;
#pragma omp fuse
    {
        for (empty = 7; empty < 4; ++empty) ++visited;
        for (nonempty = 0; nonempty < 2; ++nonempty) ++visited;
    }
#ifdef FUSE_INDEX_CLANG
    checks.check("fuse-predeclared-empty", visited == 2 && empty == 7 && nonempty == 1);
#else
    checks.check("fuse-predeclared-empty", visited == 2 && empty == 7 && nonempty == 2);
#endif
    checks.report();
    return checks.passed() ? 0 : 1;
}
