#include <omp.h>
#include "../coverage-checks.h"

struct EmptyLoopResult {
    int outer_index;
    int inner_index;
    int visits;
};

void configure_team() noexcept {
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    omp_set_num_threads(limit < 4 ? limit : 4);
}

EmptyLoopResult inspect_empty_loop(int outer_end, int inner_end, bool read_inner) noexcept {
    int x = -81;
    int y = -92;
    int visits[4]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
#pragma omp loop collapse(2) lastprivate(x, y)
        for (x = 3; x < outer_end; ++x) {
            for (y = 8; y < inner_end; ++y) {
                if (rank >= 0 && rank < 4)
                    ++visits[rank];
            }
        }
    }

    int total_visits = visits[0] + visits[1] + visits[2] + visits[3];
    return {x, read_inner ? y : 0, total_visits};
}
