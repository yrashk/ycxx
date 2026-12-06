// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: default-single-visits default-single-team default-requested-visits default-requested-team
// CHECKS: static-visits static-team cyclic-chunk-visits cyclic-chunk-ownership join-visible-writes zero-bound negative-bound

#include <omp.h>
#include "../coverage-checks.h"

constexpr int slot_count = 12;

struct Visit {
    int count;
    int owner_marker;
    int team_size;
    int level;
    int value;
};

void record_visit(Visit* slots, int index) noexcept {
    ++slots[index].count;
    slots[index].owner_marker = omp_get_thread_num() + 1;
    slots[index].team_size = omp_get_num_threads();
    slots[index].level = omp_get_level();
    slots[index].value = 40 + 3 * index;
}

void visit_default(int bound, Visit* slots) {
#pragma omp parallel for
    for (int i = 0; i < bound; ++i) {
        record_visit(slots, i);
    }
}

void visit_static(int bound, Visit* slots) {
#pragma omp parallel for schedule(static)
    for (int i = 0; i < bound; ++i) {
        record_visit(slots, i);
    }
}

void visit_chunks(int bound, Visit* slots) {
#pragma omp parallel for schedule(static, 2)
    for (int i = 0; i < bound; ++i) {
        record_visit(slots, i);
    }
}

bool visits_match(const Visit* slots, int bound) {
    for (int i = 0; i < slot_count; ++i) {
        if (slots[i].count != (i < bound ? 1 : 0))
            return false;
    }
    return true;
}

bool team_matches(const Visit* slots, int bound, int team) {
    for (int i = 0; i < bound; ++i) {
        if (slots[i].team_size != team || slots[i].level != 1 ||
            slots[i].owner_marker < 1 || slots[i].owner_marker > team)
            return false;
    }
    return true;
}

bool values_visible(const Visit* slots, int bound) {
    for (int i = 0; i < slot_count; ++i) {
        if (slots[i].value != (i < bound ? 40 + 3 * i : 0))
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<11> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(1);
    Visit single[slot_count] = {};
    visit_default(7, single);
    checks.check("default-single-visits", visits_match(single, 7));
    checks.check("default-single-team", team_matches(single, 7, 1));
    bool joined_writes = values_visible(single, 7);

    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    Visit defaults[slot_count] = {};
    visit_default(7, defaults);
    checks.check("default-requested-visits", visits_match(defaults, 7));
    checks.check("default-requested-team", team_matches(defaults, 7, team));
    joined_writes = values_visible(defaults, 7) && joined_writes;

    Visit statics[slot_count] = {};
    visit_static(7, statics);
    checks.check("static-visits", visits_match(statics, 7));
    checks.check("static-team", team_matches(statics, 7, team));
    joined_writes = values_visible(statics, 7) && joined_writes;

    Visit chunks[slot_count] = {};
    visit_chunks(11, chunks);
    checks.check("cyclic-chunk-visits", visits_match(chunks, 11));
    bool cyclic = true;
    for (int i = 0; i < 11; ++i) {
        if (chunks[i].owner_marker != (i / 2) % team + 1 ||
            chunks[i].team_size != team || chunks[i].level != 1)
            cyclic = false;
    }
    checks.check("cyclic-chunk-ownership", cyclic);
    checks.check("join-visible-writes", values_visible(chunks, 11) && joined_writes);

    Visit zero[slot_count] = {};
    visit_default(0, zero);
    visit_static(0, zero);
    visit_chunks(0, zero);
    checks.check("zero-bound", visits_match(zero, 0) && values_visible(zero, 0));

    Visit negative[slot_count] = {};
    visit_default(-3, negative);
    visit_static(-3, negative);
    visit_chunks(-3, negative);
    checks.check("negative-bound", visits_match(negative, 0) && values_visible(negative, 0));
    checks.report();
    return checks.passed() ? 0 : 1;
}
