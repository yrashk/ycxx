// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: team-size private-addresses private-storage-per-task private-values original-private-values
// CHECKS: shared-addresses shared-visibility shared-writeback serialized-private serialized-shared-address serialized-shared-write

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<11> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int value = 7;
    int other = 13;
    int* original_value = &value;
    int* original_other = &other;
    int visits[2] = {};
    int shared_scalar = 40;
    int* original_slots = visits;
    int* original_scalar = &shared_scalar;
    int* task_values[2] = {};
    int* task_others[2] = {};
    int team_sizes[2] = {};
    bool private_addresses[2] = {};
    bool private_values[2] = {};
    bool shared_addresses[2] = {};
    bool shared_visibility[2] = {};
    bool distinct_tasks = false;
#pragma omp parallel private(value, other) shared(visits, shared_scalar, original_scalar)
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
        if (assigned) {
            value = 100 + rank;
            other = 200 + rank;
            task_values[rank] = &value;
            task_others[rank] = &other;
            private_addresses[rank] = &value != original_value && &other != original_other && &value != &other;
            shared_addresses[rank] = &shared_scalar == original_scalar && &visits[0] == original_slots;
            visits[rank] = value + other;
        }
#pragma omp barrier
        if (rank == 0) {
            // Compare the copies while every task's private objects are still live.
            distinct_tasks = team == 1 || (task_values[1] && task_others[1] &&
                                          task_values[0] != task_values[1] && task_others[0] != task_others[1]);
            shared_scalar = 99;
        }
#pragma omp barrier
        if (assigned) {
            team_sizes[rank] = omp_get_num_threads();
            private_values[rank] = value == 100 + rank && other == 200 + rank;
            shared_visibility[rank] = shared_scalar == 99 && visits[team - 1 - rank] == 300 + 2 * (team - 1 - rank);
        }
    }
    int last = team - 1;
    checks.check("team-size", team_sizes[0] == team && team_sizes[last] == team);
    checks.check("private-addresses", private_addresses[0] && private_addresses[last]);
    checks.check("private-storage-per-task", distinct_tasks);
    checks.check("private-values", private_values[0] && private_values[last]);
    checks.check("original-private-values", value == 7 && other == 13);
    checks.check("shared-addresses", shared_addresses[0] && shared_addresses[last]);
    checks.check("shared-visibility", shared_visibility[0] && shared_visibility[last]);
    checks.check("shared-writeback", shared_scalar == 99 && visits[0] == 300 && visits[1] == (team == 2 ? 302 : 0));

    int serial_private = 19;
    int serial_shared = 21;
    int* original_private = &serial_private;
    int* original_shared = &serial_shared;
    bool serial_private_matches = true;
    bool serial_shared_matches = true;
    for (int encounter = 0; encounter < 2; ++encounter) {
        bool private_copy = false;
        bool shared_identity = false;
#pragma omp parallel shared(serial_shared, original_shared) num_threads(1) private(serial_private)
        {
            if (omp_get_thread_num() == 0) {
                serial_private = 50 + encounter;
                private_copy = &serial_private != original_private && serial_private == 50 + encounter &&
                               omp_get_num_threads() == 1;
                shared_identity = &serial_shared == original_shared;
                ++serial_shared;
            }
        }
        serial_private_matches = serial_private_matches && private_copy && serial_private == 19;
        serial_shared_matches = serial_shared_matches && shared_identity;
    }
    checks.check("serialized-private", serial_private_matches);
    checks.check("serialized-shared-address", serial_shared_matches);
    checks.check("serialized-shared-write", serial_shared == 23);
    checks.report();
    return checks.passed() ? 0 : 1;
}
