// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: publication-team release-acquire-publication release-acquire-reply
// CHECKS: relaxed-write-conversion relaxed-read-conversion seq-cst-round-trip

#include <omp.h>
#include "../coverage-checks.h"

void set_phase(int& phase, int value) noexcept {
#pragma omp atomic write release
    phase = value;
}

void wait_for_phase(const int* phase, int expected) noexcept {
    int observed = 0;
    do {
#pragma omp atomic read acquire
        observed = *phase;
    } while (observed != expected);
}

void receive_and_reply(int& phase, const int& payload, int& received, int& reply) noexcept {
    wait_for_phase(&phase, 1);
    received = payload;
    reply = received + 9;
    set_phase(phase, 2);
}

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int phase = 0;
    int payload = 0;
    int received = 0;
    int reply = 0;
    int acknowledged = 0;
    bool team_matches = false;
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank == 0) {
            int actual = omp_get_num_threads();
            team_matches = actual == team && omp_get_level() == 1;
            payload = 73;
            set_phase(phase, 1);
            if (actual == 1)
                receive_and_reply(phase, payload, received, reply);
            wait_for_phase(&phase, 2);
            acknowledged = reply;
        } else if (rank == 1) {
            receive_and_reply(phase, payload, received, reply);
        }
    }
    checks.check("publication-team", team_matches);
    checks.check("release-acquire-publication", received == 73);
    checks.check("release-acquire-reply", acknowledged == 82);

    int relaxed_value = 0;
    int* relaxed_slot = &relaxed_value;
    short input = -27;
#pragma omp atomic write
    *relaxed_slot = input;
    checks.check("relaxed-write-conversion", relaxed_value == -27);

    const int& relaxed_source = relaxed_value;
    long observed_wide = 0;
#pragma omp atomic read
    observed_wide = relaxed_source;
    checks.check("relaxed-read-conversion", observed_wide == -27);

    int ordered_value = 0;
    int observed_ordered = 0;
#pragma omp atomic seq_cst write
    ordered_value = 56;
#pragma omp atomic read seq_cst
    observed_ordered = ordered_value;
    checks.check("seq-cst-round-trip", ordered_value == 56 && observed_ordered == 56);
    checks.report();
    return checks.passed() ? 0 : 1;
}
