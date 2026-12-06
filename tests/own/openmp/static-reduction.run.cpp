// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: odd-trip-reduction odd-trip-visits zero-trip-reduction zero-trip-visits
// CHECKS: negative-bound-reduction negative-bound-visits

#include "../coverage-checks.h"

void check_loop(ycxx_test::Checks<6>& checks, int bound, int expected_total,
                const char* reduction_check, const char* visits_check) {
    int total = 11;
    int visits[7] = {};
#pragma omp parallel for schedule(static) reduction(+:total)
    for (int i = 0; i < bound; ++i) {
        int contribution = i + 1;
        visits[i] = contribution;
        total += contribution;
    }
    bool visits_match = true;
    for (int i = 0; i < 7; ++i) {
        int expected = i < bound ? i + 1 : 0;
        if (visits[i] != expected)
            visits_match = false;
    }
    checks.check(reduction_check, total == expected_total);
    checks.check(visits_check, visits_match);
}

int main() {
    ycxx_test::Checks<6> checks;
    check_loop(checks, 7, 39, "odd-trip-reduction", "odd-trip-visits");
    check_loop(checks, 0, 11, "zero-trip-reduction", "zero-trip-visits");
    check_loop(checks, -3, 11, "negative-bound-reduction", "negative-bound-visits");
    checks.report();
    return checks.passed() ? 0 : 1;
}
