#include <omp.h>

void add_from_peer(int& value) noexcept;

void add_from_main(int& value) noexcept {
#pragma omp critical(critical_fixture_split_counter)
    {
        value += 2;
    }
}

int main() {
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int total = 13;
    bool context[2] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < team)
            context[rank] = omp_get_num_threads() == team && omp_get_level() == 1;
#pragma omp barrier
        for (int i = 0; i < 8192; ++i) {
            if (rank == 0)
                add_from_main(total);
            else
                add_from_peer(total);
        }
    }
    return context[0] && context[team - 1] && total == 13 + (team == 2 ? 5 : 2) * 8192 ? 0 : 1;
}
