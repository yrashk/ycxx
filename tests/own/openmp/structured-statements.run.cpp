// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: pragma-expression following-statement if-true-branch if-false-branch switch-selection for-iteration

#include <omp.h>
#include "../coverage-checks.h"

int select_branch(bool condition) {
    int result = 0;
#pragma omp parallel num_threads(1)
    if (condition)
        result = 20 + omp_get_level();
    else
        result = 30 + omp_get_level();
    return result;
}

int select_case(int selector) {
    int result = 0;
#pragma omp parallel num_threads(1)
    switch (selector) {
    case 2:
        result = 60 + omp_get_level();
    }
    return result;
}

int main() {
    ycxx_test::Checks<6> checks;
    int expression_result = 0;
    _Pragma("omp parallel num_threads(1)") expression_result = 10 + omp_get_level();
    int following_level = omp_get_level();
    checks.check("pragma-expression", expression_result == 11);
    checks.check("following-statement", following_level == 0);
    checks.check("if-true-branch", select_branch(true) == 21);
    checks.check("if-false-branch", select_branch(false) == 31);
    checks.check("switch-selection", select_case(2) == 61 && select_case(3) == 0);

    int visits[4] = {};
#pragma omp parallel num_threads(1)
    for (int i = 0; i < 4; ++i)
        visits[i] = 10 * i + omp_get_level();
    checks.check("for-iteration", visits[0] == 1 && visits[1] == 11 && visits[2] == 21 && visits[3] == 31);
    checks.report();
    return checks.passed() ? 0 : 1;
}
