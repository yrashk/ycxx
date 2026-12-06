// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: lexical-default-visits lexical-default-binding lexical-default-barrier orphaned-chunk-visits
// CHECKS: orphaned-chunk-binding orphaned-loop-barrier lexical-static-visits lexical-static-binding lexical-static-barrier
// CHECKS: predeclared-induction-storage predeclared-induction-restored

#include <omp.h>
#include "../coverage-checks.h"

struct WorksharingVisit {
    int count;
    int rank;
    int team;
    int level;
    int value;
};

void record_worksharing_visit(WorksharingVisit* slots, int index) noexcept {
    ++slots[index].count;
    slots[index].rank = omp_get_thread_num();
    slots[index].team = omp_get_num_threads();
    slots[index].level = omp_get_level();
    slots[index].value = 30 + index;
}

void visit_orphaned_chunks(WorksharingVisit* slots, int bound) noexcept {
#pragma omp for schedule(static, 2)
    for (int i = 0; i < bound; ++i) {
        record_worksharing_visit(slots, i);
    }
}

bool published(const WorksharingVisit* slots, int bound) noexcept {
    for (int i = 0; i < bound; ++i) {
        if (slots[i].value != 30 + i)
            return false;
    }
    return true;
}

bool visited_once(const WorksharingVisit* slots, int bound) {
    for (int i = 0; i < bound; ++i) {
        if (slots[i].count != 1)
            return false;
    }
    return slots[bound].count == 0;
}

bool bound_to_team(const WorksharingVisit* slots, int bound, int team) {
    for (int i = 0; i < bound; ++i) {
        if (slots[i].rank < 0 || slots[i].rank >= team || slots[i].team != team || slots[i].level != 1)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<11> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int bound = 11;
    WorksharingVisit defaults[12] = {};
    WorksharingVisit chunks[12] = {};
    WorksharingVisit statics[12] = {};
    WorksharingVisit predeclared[12] = {};
    bool default_visible[2] = {};
    bool chunks_visible[2] = {};
    bool static_visible[2] = {};
    bool separate_storage[12] = {};
    bool induction_restored[2] = {};
    int induction = 17;
#pragma omp parallel private(induction)
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
#pragma omp for
        for (int i = 0; i < bound; ++i) {
            record_worksharing_visit(defaults, i);
        }
        if (assigned)
            default_visible[rank] = published(defaults, bound);

        visit_orphaned_chunks(chunks, bound);
        if (assigned)
            chunks_visible[rank] = published(chunks, bound);

#pragma omp for schedule(static)
        for (int i = 0; i < bound; ++i) {
            record_worksharing_visit(statics, i);
        }
        if (assigned)
            static_visible[rank] = published(statics, bound);

        induction = 70 + rank;
        int* enclosing_induction = &induction;
#pragma omp for schedule(static)
        for (induction = 0; induction < bound; ++induction) {
            record_worksharing_visit(predeclared, induction);
            separate_storage[induction] = &induction != enclosing_induction;
        }
        if (assigned)
            induction_restored[rank] = induction == 70 + rank;
    }
    int last = team - 1;
    checks.check("lexical-default-visits", visited_once(defaults, bound));
    checks.check("lexical-default-binding", bound_to_team(defaults, bound, team));
    checks.check("lexical-default-barrier", default_visible[0] && default_visible[last]);

    bool cyclic = true;
    for (int i = 0; i < bound; ++i) {
        if (chunks[i].rank != (i / 2) % team)
            cyclic = false;
    }
    checks.check("orphaned-chunk-visits", visited_once(chunks, bound));
    checks.check("orphaned-chunk-binding", cyclic && bound_to_team(chunks, bound, team));
    checks.check("orphaned-loop-barrier", chunks_visible[0] && chunks_visible[last]);

    checks.check("lexical-static-visits", visited_once(statics, bound));
    checks.check("lexical-static-binding", bound_to_team(statics, bound, team));
    checks.check("lexical-static-barrier", static_visible[0] && static_visible[last]);

    bool separate = true;
    for (int i = 0; i < bound; ++i)
        separate = separate && separate_storage[i];
    checks.check("predeclared-induction-storage", separate && visited_once(predeclared, bound));
    checks.check("predeclared-induction-restored", induction_restored[0] && induction_restored[last] && induction == 17);
    checks.report();
    return checks.passed() ? 0 : 1;
}
