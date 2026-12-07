// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: collapse-one-increasing-index collapse-two-declared-visits collapse-two-rectangular-visits collapse-third-axis-serial-recurrence collapse-reverse-lastprivate collapse-single-listed-index collapse-parallel-completion

#include <omp.h>
#include "../coverage-checks.h"

bool exactly_once(const int* visits, int count) noexcept {
    for (int i = 0; i < count; ++i) {
        if (visits[i] != 1)
            return false;
    }
    return true;
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 4 ? limit : 4;
    omp_set_num_threads(team);

    int depth_one[3]{};
    int declared[6]{};
    int rectangular[15]{};
    int recurrence[60]{};
    int single_list[6]{};
    bool completed[4]{};

    int x_first = -2;
    int x_last = 0;
    int y_first = 3;
    int y_end = 8;
    int x = -81;
    int y = -92;
    int unlisted = -41;
    int listed = -53;
#pragma omp parallel
    {
#pragma omp loop collapse(1)
        for (int index = x_first; index <= x_last; ++index)
            ++depth_one[index - x_first];

#pragma omp loop bind(parallel) collapse(2)
        for (int row = 2; row < 4; ++row) {
            for (int column = -3; column < 0; ++column)
                ++declared[3 * (row - 2) + column + 3];
        }

#pragma omp loop collapse(2) lastprivate(y, x)
        for (x = x_first; x <= x_last; ++x) {
            for (y = y_first; y < y_end; ++y) {
                int point = 5 * (x - x_first) + y - y_first;
                int first = 4 * point;
                ++rectangular[point];
                recurrence[first] = 2 * x + y;
                for (int stage = 1; stage < 4; ++stage)
                    recurrence[first + stage] = 2 * recurrence[first + stage - 1] + stage;
            }
        }
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 4)
            completed[rank] = omp_get_num_threads() == team && x == 1 && y == 8 &&
                              exactly_once(rectangular, 15);

#pragma omp loop collapse(2) lastprivate(listed)
        for (unlisted = 1; unlisted <= 2; ++unlisted) {
            for (listed = -4; listed < -1; ++listed)
                ++single_list[3 * (unlisted - 1) + listed + 4];
        }
    }

    bool serial_recurrence = true;
    for (int point = 0; point < 15; ++point) {
        int row = x_first + point / 5;
        int column = y_first + point % 5;
        int initial = 2 * row + column;
        serial_recurrence = serial_recurrence && recurrence[4 * point] == initial &&
                            recurrence[4 * point + 1] == 2 * initial + 1 &&
                            recurrence[4 * point + 2] == 4 * initial + 4 &&
                            recurrence[4 * point + 3] == 8 * initial + 11;
    }
    bool all_completed = true;
    for (int rank = 0; rank < team; ++rank)
        all_completed = all_completed && completed[rank];

    checks.check("collapse-one-increasing-index", exactly_once(depth_one, 3));
    checks.check("collapse-two-declared-visits", exactly_once(declared, 6));
    checks.check("collapse-two-rectangular-visits", exactly_once(rectangular, 15));
    checks.check("collapse-third-axis-serial-recurrence", serial_recurrence);
    checks.check("collapse-reverse-lastprivate", x == 1 && y == 8);
    checks.check("collapse-single-listed-index", exactly_once(single_list, 6) && listed == -1);
    checks.check("collapse-parallel-completion", all_completed);
    checks.report();
    return checks.passed() ? 0 : 1;
}
