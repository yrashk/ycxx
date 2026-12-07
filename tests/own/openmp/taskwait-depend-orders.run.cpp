// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: taskwait-depend-binding-team taskwait-depend-in-out-predecessor taskwait-depend-out-in-predecessor taskwait-depend-reference-locator taskwait-depend-unrelated-at-full-wait

#include <omp.h>
#include "../coverage-checks.h"

void publish(int& flag, int value) noexcept {
#pragma omp atomic write relaxed
    flag = value;
}

int observe(int& flag) noexcept {
    int value = 0;
#pragma omp atomic read relaxed
    value = flag;
    return value;
}

struct Results {
    int workers;
    int read_after_write;
    int write_after_read;
    int alias_result;
    int at_full_wait;
};

void wait_for_scalar_predecessors(Results& results) noexcept {
    int write_key = 0;
    int write_effect = 0;
#pragma omp task depend(out: write_key) shared(write_effect)
    publish(write_effect, 11);
#pragma omp taskwait depend(in: write_key)
    results.read_after_write = observe(write_effect);

    int read_key = 0;
    int read_effect = 0;
#pragma omp task depend(in: read_key) shared(read_effect)
    publish(read_effect, 23);
#pragma omp taskwait depend(out: read_key)
    results.write_after_read = observe(read_effect);

    int original = 0;
    int& alias = original;
    int alias_effect = 0;
    int unrelated_effect = 0;
#pragma omp task depend(out: original) shared(alias_effect)
    publish(alias_effect, 37);
#pragma omp task shared(unrelated_effect)
    publish(unrelated_effect, 53);
#pragma omp taskwait depend(inout: alias)
    results.alias_result = observe(alias_effect);
#pragma omp taskwait
    results.at_full_wait = observe(unrelated_effect);
}

int main() {
    ycxx_test::Checks<5> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    Results results{};
#pragma omp parallel
#pragma omp single
    {
        results.workers = omp_get_num_threads();
        wait_for_scalar_predecessors(results);
    }
    checks.check("taskwait-depend-binding-team", results.workers == team);
    checks.check("taskwait-depend-in-out-predecessor", results.read_after_write == 11);
    checks.check("taskwait-depend-out-in-predecessor", results.write_after_read == 23);
    checks.check("taskwait-depend-reference-locator", results.alias_result == 37);
    checks.check("taskwait-depend-unrelated-at-full-wait", results.at_full_wait == 53);
    checks.report();
    return checks.passed() ? 0 : 1;
}
