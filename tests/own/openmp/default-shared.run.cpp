// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: default-shared-addresses default-shared-visibility default-shared-writeback explicit-shared-writeback
// CHECKS: explicit-private-storage explicit-private-original default-with-num-threads

#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int value = 20;
    int implicit_slots[2] = {};
    int explicit_slots[2] = {};
    int* value_address = &value;
    int* slots_address = implicit_slots;
    int local = 17;
    int* original_local = &local;
    int* private_addresses[2] = {};
    bool address_matches[2] = {};
    bool visibility_matches[2] = {};
    bool private_matches[2] = {};
    bool separate_copies = false;
#pragma omp parallel private(local) default(shared) shared(explicit_slots)
    {
        int rank = omp_get_thread_num();
        bool assigned = rank >= 0 && rank < team;
        if (assigned) {
            local = 100 + rank;
            private_addresses[rank] = &local;
            address_matches[rank] = &value == value_address && &implicit_slots[0] == slots_address;
            implicit_slots[rank] = value + rank;
            explicit_slots[rank] = local;
        }
#pragma omp barrier
        if (rank == 0) {
            // The other task keeps its private object live through the next barrier.
            separate_copies = team == 1 || (private_addresses[0] && private_addresses[1] &&
                                            private_addresses[0] != private_addresses[1]);
            value = 80;
        }
#pragma omp barrier
        if (assigned) {
            int peer = team - 1 - rank;
            visibility_matches[rank] = value == 80 && implicit_slots[peer] == 20 + peer &&
                                       omp_get_num_threads() == team && omp_get_level() == 1;
            private_matches[rank] = &local != original_local && local == 100 + rank;
        }
    }
    int last = team - 1;
    checks.check("default-shared-addresses", address_matches[0] && address_matches[last]);
    checks.check("default-shared-visibility", visibility_matches[0] && visibility_matches[last]);
    checks.check("default-shared-writeback", value == 80 && implicit_slots[0] == 20 &&
                                            implicit_slots[1] == (team == 2 ? 21 : 0));
    checks.check("explicit-shared-writeback", explicit_slots[0] == 100 && explicit_slots[1] == (team == 2 ? 101 : 0));
    checks.check("explicit-private-storage", separate_copies && private_matches[0] && private_matches[last]);
    checks.check("explicit-private-original", local == 17);

    int serial_local = 3;
    int serial_implicit = 5;
    int serial_explicit = 0;
#pragma omp parallel num_threads(1) shared(serial_explicit) default(shared) private(serial_local)
    {
        serial_local = 17;
        serial_implicit += serial_local;
        serial_explicit = omp_get_num_threads();
    }
    checks.check("default-with-num-threads", serial_local == 3 && serial_implicit == 22 && serial_explicit == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
