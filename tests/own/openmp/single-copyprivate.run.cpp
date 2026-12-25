// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: copyprivate-orphaned-values copyprivate-consecutive-broadcasts copyprivate-distinct-private-storage copyprivate-firstprivate-storage

#include <omp.h>
#include "../coverage-checks.h"

void observe_broadcast(int* shared, int& winners, int* received, bool** addresses) noexcept {
    int rank = omp_get_thread_num();
    int value = -1;
    double fraction = -1.0;
    int* pointer = nullptr;
    bool visited = false;
    addresses[rank] = &visited;
#pragma omp single copyprivate(value, pointer) copyprivate(fraction)
    {
        value = 23;
        fraction = 4.5;
        pointer = shared;
        ++winners;
    }
    received[rank] = value == 23 && fraction == 4.5 && pointer == shared;
    bool distinct = addresses[rank] == &visited;
    for (int i = 0; i < omp_get_num_threads(); ++i)
        if (i != rank) distinct = distinct && addresses[i] != &visited;
#pragma omp single copyprivate(value, pointer, fraction)
    {
        value = 34;
        fraction = 1.5;
        pointer = shared + 1;
        ++winners;
    }
    received[rank] |= (value == 34 && fraction == 1.5 && pointer == shared + 1) ? 2 : 0;
    received[rank] |= distinct ? 4 : 0;
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    int team = omp_get_thread_limit() >= 4 ? 4 : omp_get_thread_limit();
    omp_set_num_threads(team);
    int shared[2]{};
    int winners = 0;
    int received[4]{};
    bool* addresses[4]{};
    int firstprivate_value = 13;
#pragma omp parallel shared(shared, winners, received, addresses) firstprivate(firstprivate_value)
    {
        int rank = omp_get_thread_num();
        observe_broadcast(shared, winners, received, addresses);
#pragma omp single copyprivate(firstprivate_value)
        { firstprivate_value *= 3; }
        received[rank] |= firstprivate_value == 39 ? 8 : 0;
    }
    int all = received[0];
    for (int i = 1; i < team; ++i) all &= received[i];
    checks.check("copyprivate-orphaned-values", (all & 1) != 0);
    checks.check("copyprivate-consecutive-broadcasts", (all & 2) != 0 && winners == 2);
    checks.check("copyprivate-distinct-private-storage", (all & 4) != 0);
    checks.check("copyprivate-firstprivate-storage", (all & 8) != 0 && firstprivate_value == 13);
    checks.report();
    return checks.passed() ? 0 : 1;
}
