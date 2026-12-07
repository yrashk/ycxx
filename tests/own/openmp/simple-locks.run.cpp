// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: independent-locks lock-probe-team peer-tests-held-lock peer-tests-independent-lock unlocked-lock-test
// CHECKS: contended-simple-total contended-hinted-total reinitialized-simple-lock reinitialized-hinted-lock

#include <omp.h>
#include "../coverage-checks.h"

constexpr int rounds = 8192;

bool test_and_release(omp_lock_t& lock) noexcept {
    if (omp_test_lock(&lock) == 0)
        return false;
    omp_unset_lock(&lock);
    return true;
}

void publish_lock_phase(int& phase, int value) noexcept {
#pragma omp atomic write release
    phase = value;
}

void await_lock_phase(const int& phase, int value) noexcept {
    int observed = 0;
    do {
#pragma omp atomic read acquire
        observed = phase;
    } while (observed != value);
}

int main() {
    ycxx_test::Checks<9> checks;
    omp_lock_t simple;
    omp_lock_t hinted;
    omp_init_lock(&simple);
    omp_init_lock_with_hint(&hinted, omp_sync_hint_contended);

    omp_set_lock(&simple);
    bool independent = test_and_release(hinted);
    omp_unset_lock(&simple);
    checks.check("independent-locks", independent);

    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int phase = 0;
    bool context[2] = {};
    bool held_tests_fail = false;
    bool independent_peer = false;
    bool available_after_release = false;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        int actual = omp_get_num_threads();
        if (rank >= 0 && rank < team)
            context[rank] = actual == team && omp_get_level() == 1;
        if (rank == 0) {
            omp_set_lock(&simple);
            publish_lock_phase(phase, 1);
            // The owner waits for the peer to return from both failed tests before unlocking.
            if (actual > 1)
                await_lock_phase(phase, 2);
            omp_unset_lock(&simple);
            publish_lock_phase(phase, 3);
            if (actual == 1)
                available_after_release = test_and_release(simple);
        } else if (rank == 1) {
            await_lock_phase(phase, 1);
            bool first = test_and_release(simple);
            bool second = test_and_release(simple);
            held_tests_fail = !first && !second;
            independent_peer = test_and_release(hinted);
            publish_lock_phase(phase, 2);
            await_lock_phase(phase, 3);
            available_after_release = test_and_release(simple);
        }
    }
    checks.check("lock-probe-team", context[0] && context[team - 1]);
    checks.check("peer-tests-held-lock", team == 2 ? held_tests_fail : phase == 3);
    checks.check("peer-tests-independent-lock", team == 2 ? independent_peer : independent);
    checks.check("unlocked-lock-test", available_after_release);

    int simple_total = 11;
    int hinted_total = 13;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
#pragma omp barrier
        for (int i = 0; i < rounds; ++i) {
            omp_set_lock(&simple);
            ++simple_total;
            omp_unset_lock(&simple);

            omp_set_lock(&hinted);
            hinted_total += rank + 1;
            omp_unset_lock(&hinted);
        }
    }
    checks.check("contended-simple-total", simple_total == 11 + rounds * team);
    checks.check("contended-hinted-total", hinted_total == 13 + rounds * (team == 2 ? 3 : 1));

    omp_destroy_lock(&simple);
    omp_destroy_lock(&hinted);
    omp_init_lock(&simple);
    omp_init_lock_with_hint(&hinted, omp_sync_hint_uncontended);
    checks.check("reinitialized-simple-lock", test_and_release(simple));
    checks.check("reinitialized-hinted-lock", test_and_release(hinted));
    omp_destroy_lock(&simple);
    omp_destroy_lock(&hinted);
    checks.report();
    return checks.passed() ? 0 : 1;
}
