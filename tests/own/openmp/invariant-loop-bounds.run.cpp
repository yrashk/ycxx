// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: combined-less-visits combined-cyclic-owners combined-empty-inclusive
// CHECKS: standalone-inclusive-visits standalone-inclusive-team standalone-not-equal-visits standalone-not-equal-owners

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slots = 10;

struct BoundVisit {
    int count;
    int owner;
};

void record_bound_visit(BoundVisit* visits, int i, int team) noexcept {
    ++visits[i].count;
    visits[i].owner = omp_get_level() == 1 && omp_get_num_threads() == team ? omp_get_thread_num() + 1 : -1;
}

bool bound_visits_match(const BoundVisit* visits, int first, int end) {
    for (int i = 0; i < slots; ++i) {
        if (visits[i].count != (i >= first && i < end ? 1 : 0))
            return false;
    }
    return true;
}

bool bound_owners_match(const BoundVisit* visits, int first, int end, int team, int chunk) {
    for (int i = 0; i < slots; ++i) {
        int owner = visits[i].owner;
        if (i < first || i >= end) {
            if (owner != 0)
                return false;
        } else if (chunk > 0) {
            if (owner != ((i - first) / chunk) % team + 1)
                return false;
        } else if (owner < 1 || owner > team) {
            return false;
        }
    }
    return true;
}

void check_bounds(ycxx_test::Checks<7>& checks, int team, int base, int gain, int cut) {
    BoundVisit less[slots] = {};
#pragma omp parallel for schedule(static, 2)
    for (int i = 2; i < (base + (gain - cut)); ++i) {
        record_bound_visit(less, i, team);
    }
    checks.check("combined-less-visits", bound_visits_match(less, 2, 8));
    checks.check("combined-cyclic-owners", bound_owners_match(less, 2, 8, team, 2));

    BoundVisit empty[slots] = {};
#pragma omp parallel for schedule(static)
    for (int i = 4; i <= ((base - gain) + 1); ++i) {
        record_bound_visit(empty, i, team);
    }
    checks.check("combined-empty-inclusive", bound_visits_match(empty, 0, 0) &&
                                            bound_owners_match(empty, 0, 0, team, 0));

    BoundVisit inclusive[slots] = {};
    BoundVisit not_equal[slots] = {};
#pragma omp parallel
    {
#pragma omp for schedule(static)
        for (int i = 1; i <= (base - (cut - 3)); ++i) {
            record_bound_visit(inclusive, i, team);
        }
#pragma omp for schedule(static, 1)
        for (int i = 3; i != ((base + gain) - cut); i++) {
            record_bound_visit(not_equal, i, team);
        }
    }
    checks.check("standalone-inclusive-visits", bound_visits_match(inclusive, 1, 8));
    checks.check("standalone-inclusive-team", bound_owners_match(inclusive, 1, 8, team, 0));
    checks.check("standalone-not-equal-visits", bound_visits_match(not_equal, 3, 8));
    checks.check("standalone-not-equal-owners", bound_owners_match(not_equal, 3, 8, team, 1));
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    check_bounds(checks, team, 6, 4, 2);
    checks.report();
    return checks.passed() ? 0 : 1;
}
