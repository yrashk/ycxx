// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: ordered-orphaned-static ordered-dynamic-runtime-stride ordered-skipped-iterations ordered-outside-region-overlap

#include <omp.h>
#include "../coverage-checks.h"

void record_ordered(int* output, int& count, int index) noexcept {
#pragma omp ordered threads
    { output[count++] = index; }
}

int main() {
    ycxx_test::Checks<4> checks;
    omp_set_dynamic(0);
    int limit = omp_get_thread_limit();
    int team = limit >= 4 ? 4 : limit;
    omp_set_num_threads(team);
    int static_trace[17]{};
    int static_count = 0;
#pragma omp parallel for ordered schedule(static, 2)
    for (int i = 0; i < 17; ++i) {
        if (i % 3 == 0) continue;
        record_ordered(static_trace, static_count, i);
    }
    int expected = 0;
    bool static_ok = true;
    for (int i = 0; i < 17; ++i)
        if (i % 3 != 0) static_ok = static_ok && static_trace[expected++] == i;
    int dynamic_trace[14]{};
    int dynamic_count = 0;
    int stride = 3;
#pragma omp parallel for ordered schedule(dynamic, 2)
    for (int i = -4; i < 36; i += stride) {
        if (i == 8 || i == 17) continue;
#pragma omp ordered
        { dynamic_trace[dynamic_count++] = i; }
    }
    int dynamic_expected = 0;
    bool dynamic_ok = true;
    for (int i = -4; i < 36; i += 3)
        if (i != 8 && i != 17) dynamic_ok = dynamic_ok && dynamic_trace[dynamic_expected++] == i;

    int progress = 0;
    int overlap = 0;
    int final_trace[2]{};
    int final_count = 0;
#pragma omp parallel for ordered schedule(static, 1)
    for (int i = 0; i < 2; ++i) {
        if (i == 1) {
#pragma omp atomic write
            progress = 1;
        } else if (omp_get_num_threads() > 1) {
            double until = omp_get_wtime() + 2.0;
            do {
#pragma omp atomic read
                overlap = progress;
            } while (overlap == 0 && omp_get_wtime() < until);
        }
        record_ordered(final_trace, final_count, i);
    }
    checks.check("ordered-orphaned-static", static_ok);
    checks.check("ordered-dynamic-runtime-stride", dynamic_ok);
    checks.check("ordered-skipped-iterations", static_count == expected && dynamic_count == dynamic_expected);
    checks.check("ordered-outside-region-overlap", final_count == 2 && final_trace[0] == 0 && final_trace[1] == 1 && (team == 1 || overlap == 1));
    checks.report();
    return checks.passed() ? 0 : 1;
}
