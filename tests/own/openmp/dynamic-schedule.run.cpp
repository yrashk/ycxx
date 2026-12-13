// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: dynamic-strided-visits dynamic-chunk-ownership dynamic-reduction dynamic-cursor-reset dynamic-empty-range dynamic-large-chunk

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    int team = omp_get_thread_limit() >= 4 ? 4 : omp_get_thread_limit();
    omp_set_num_threads(team);
    int visits[4][25]{};
    int sum = 17;
#pragma omp parallel for schedule(dynamic, 3) reduction(+:sum)
    for (int i = 2; i < 77; i += 3) {
        int rank = omp_get_thread_num();
        ++visits[rank][(i - 2) / 3];
        sum += i;
    }
    int owner = -1;
    bool once = true;
    bool chunked = true;
    for (int i = 0; i < 25; ++i) {
        int count = 0;
        int rank = -1;
        for (int j = 0; j < team; ++j) {
            count += visits[j][i];
            if (visits[j][i] != 0) rank = j;
        }
        once = once && count == 1;
        if (i % 3 == 0) owner = rank;
        else chunked = chunked && owner == rank;
    }
    int default_chunk = 0;
#pragma omp parallel for schedule(dynamic) reduction(+:default_chunk)
    for (int i = 0; i < 23; ++i) { default_chunk += i + 1; }
    int empty = -3;
    int lower = 4;
#pragma omp parallel for schedule(dynamic, 2) reduction(+:empty)
    for (int i = lower; i < 2; ++i) { empty += i; }
    int large = 0;
#pragma omp parallel for schedule(dynamic, 2147483647) reduction(+:large)
    for (int i = 0; i < 3; ++i) { large += i + 1; }
    checks.check("dynamic-strided-visits", once);
    checks.check("dynamic-chunk-ownership", chunked);
    checks.check("dynamic-reduction", sum == 967);
    checks.check("dynamic-cursor-reset", default_chunk == 276);
    checks.check("dynamic-empty-range", empty == -3);
    checks.check("dynamic-large-chunk", large == 6);
    checks.report();
    return checks.passed() ? 0 : 1;
}
