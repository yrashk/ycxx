// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: serial-resolution-positive serial-elapsed-progresses timer-team-size team-resolution-positive team-elapsed-progresses

#include <errno.h>
#include <omp.h>
#include <time.h>

#include "../coverage-checks.h"

bool sleep_briefly() noexcept {
    timespec requested{0, 20000000};
    timespec remaining{};
    while (nanosleep(&requested, &remaining) != 0) {
        if (errno != EINTR)
            return false;
        requested = remaining;
    }
    return true;
}

bool elapsed_progresses(double tick) noexcept {
    double started = omp_get_wtime();
    double requested_seconds = 0.0;
    do {
        if (!sleep_briefly())
            return false;
        double elapsed = omp_get_wtime() - started;
        if (elapsed > 0.0)
            return true;
        if (elapsed != 0.0)
            return false;
        requested_seconds += 0.02;
    } while (requested_seconds < 2.0 * tick);
    return false;
}

int main() {
    ycxx_test::Checks<5> checks;
    double serial_tick = omp_get_wtick();
    checks.check("serial-resolution-positive", serial_tick > 0.0);
    checks.check("serial-elapsed-progresses", elapsed_progresses(serial_tick));

    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int expected_team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(expected_team);
    bool team_size[2]{};
    bool positive_tick[2]{};
    bool progressed[2]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2) {
            double tick = omp_get_wtick();
            team_size[rank] = omp_get_num_threads() == expected_team;
            positive_tick[rank] = tick > 0.0;
            progressed[rank] = elapsed_progresses(tick);
        }
    }
    checks.check("timer-team-size", team_size[0] && team_size[expected_team - 1]);
    checks.check("team-resolution-positive", positive_tick[0] && positive_tick[expected_team - 1]);
    checks.check("team-elapsed-progresses", progressed[0] && progressed[expected_team - 1]);
    checks.report();
    return checks.passed() ? 0 : 1;
}
