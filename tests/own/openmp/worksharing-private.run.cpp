// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: nowait-private-visits nowait-private-values nowait-private-addresses nowait-private-cyclic-owners
// CHECKS: enclosing-values-preserved following-worksharing-visits following-enclosing-values following-enclosing-addresses

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slots = 10;

struct Record {
    int visits;
    int owner;
    int index;
    int integer;
    float narrow;
    double wide;
    bool distinct_addresses;
    bool original_addresses;
};

void run_worksharing(Record* first, Record* following, bool* preserved, int bound, int team) noexcept {
    int rank = omp_get_thread_num();
    // Each call has its own enclosing objects, even if a loop uses them by mistake.
    int index = 70 + rank;
    int integer = 90 + rank;
    float narrow = 110.5f + rank;
    double wide = 130.25 + rank;
    int* original_index = &index;
    int* original_integer = &integer;
    float* original_narrow = &narrow;
    double* original_wide = &wide;

#pragma omp for schedule(static, 1) private(index, integer, narrow, wide) nowait
    for (index = 2; index <= bound; ++index) {
        integer = 5 * index + 1;
        narrow = 20.0f + 0.5f * index;
        wide = 40.0 + 0.25 * index;
        Record& row = first[index];
        ++row.visits;
        row.owner = omp_get_thread_num() + 1;
        row.index = index;
        row.integer = integer;
        row.narrow = narrow;
        row.wide = wide;
        row.distinct_addresses = &index != original_index && &integer != original_integer &&
                                 &narrow != original_narrow && &wide != original_wide;
    }
    if (rank >= 0 && rank < team) {
        preserved[rank] = omp_get_level() == 1 && omp_get_num_threads() == team &&
                          index == 70 + rank && integer == 90 + rank &&
                          narrow == 110.5f + rank && wide == 130.25 + rank;
    }

    // This loop records only its own task's enclosing values and uses disjoint output.
#pragma omp for schedule(static)
    for (int i = 0; i < bound; ++i) {
        Record& row = following[i];
        ++row.visits;
        row.owner = omp_get_thread_num() + 1;
        row.index = index;
        row.integer = integer;
        row.narrow = narrow;
        row.wide = wide;
        row.original_addresses = &index == original_index && &integer == original_integer &&
                                 &narrow == original_narrow && &wide == original_wide;
    }
}

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bound = 8;
    Record first[slots] = {};
    Record following[slots] = {};
    bool preserved[2] = {};
#pragma omp parallel
    {
        run_worksharing(first, following, preserved, bound, team);
    }
    bool first_visits = true;
    bool first_values = true;
    bool first_addresses = true;
    bool first_owners = true;
    bool following_visits = true;
    bool following_values = true;
    bool following_addresses = true;
    for (int i = 0; i < slots; ++i) {
        bool in_first = i >= 2 && i <= bound;
        first_visits = first_visits && first[i].visits == (in_first ? 1 : 0);
        first_owners = first_owners && first[i].owner == (in_first ? (i - 2) % team + 1 : 0);
        if (in_first) {
            first_values = first_values && first[i].index == i && first[i].integer == 5 * i + 1 &&
                           first[i].narrow == 20.0f + 0.5f * i && first[i].wide == 40.0 + 0.25 * i;
            first_addresses = first_addresses && first[i].distinct_addresses;
        }
        bool in_following = i < bound;
        following_visits = following_visits && following[i].visits == (in_following ? 1 : 0);
        if (in_following) {
            int rank = following[i].owner - 1;
            following_values = following_values && rank >= 0 && rank < team &&
                               following[i].index == 70 + rank && following[i].integer == 90 + rank &&
                               following[i].narrow == 110.5f + rank && following[i].wide == 130.25 + rank;
            following_addresses = following_addresses && following[i].original_addresses;
        }
    }
    checks.check("nowait-private-visits", first_visits);
    checks.check("nowait-private-values", first_values);
    checks.check("nowait-private-addresses", first_addresses);
    checks.check("nowait-private-cyclic-owners", first_owners);
    checks.check("enclosing-values-preserved", preserved[0] && preserved[team - 1]);
    checks.check("following-worksharing-visits", following_visits);
    checks.check("following-enclosing-values", following_values);
    checks.check("following-enclosing-addresses", following_addresses);
    checks.report();
    return checks.passed() ? 0 : 1;
}
