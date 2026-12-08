// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: orphan-sections-exactly-once orphan-sections-compound-values orphan-sections-implicit-barrier sections-explicit-empty-compound parallel-sections-exactly-once parallel-sections-shared-results parallel-sections-requested-team

#include <omp.h>
#include "../coverage-checks.h"

void record_section(int& hits, int& value, int result) noexcept {
#pragma omp atomic update relaxed
    hits += 1;
#pragma omp atomic write relaxed
    value = result;
}

int observe_section(int& value) noexcept {
    int observed = 0;
#pragma omp atomic read relaxed
    observed = value;
    return observed;
}

void run_orphaned_sections(int* visits, int* values) noexcept {
#pragma omp sections
    {
        {
            int first = 5;
            first *= 3;
            record_section(visits[0], values[0], first);
        }
#pragma omp section
        {
            int second = 19;
            second += 4;
            record_section(visits[1], values[1], second);
        }
#pragma omp section
        record_section(visits[2], values[2], 35);
#pragma omp section
        {}
    }
}

int main() {
    ycxx_test::Checks<7> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int orphan_visits[3]{};
    int orphan_values[3]{};
    bool complete_on_return[2]{};
    bool past_empty_compound[2]{};
#pragma omp parallel
    {
        run_orphaned_sections(orphan_visits, orphan_values);
        bool finished = observe_section(orphan_values[0]) == 15 &&
                        observe_section(orphan_values[1]) == 23 &&
                        observe_section(orphan_values[2]) == 35;
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < 2)
            complete_on_return[rank] = finished && omp_get_num_threads() == team;

#pragma omp sections
        {
#pragma omp section
            {}
        }
        if (rank >= 0 && rank < 2)
            past_empty_compound[rank] = true;
    }

    int combined_visits[3]{};
    int combined_values[3]{};
    int sizes[3]{};
    int adjustment = 4;
#pragma omp parallel sections num_threads(2) shared(combined_visits, combined_values, sizes) default(shared)
    {
        {
            int temporary = 11;
            temporary += adjustment;
            record_section(combined_visits[0], combined_values[0], 2 * temporary);
            sizes[0] = omp_get_num_threads();
        }
#pragma omp section
        {
            int temporary = 7;
            temporary *= 5;
            record_section(combined_visits[1], combined_values[1], temporary);
            sizes[1] = omp_get_num_threads();
        }
#pragma omp section
        {
            int temporary = 41;
            record_section(combined_visits[2], combined_values[2], temporary);
            sizes[2] = omp_get_num_threads();
        }
    }

    checks.check("orphan-sections-exactly-once",
                 orphan_visits[0] == 1 && orphan_visits[1] == 1 && orphan_visits[2] == 1);
    checks.check("orphan-sections-compound-values",
                 orphan_values[0] == 15 && orphan_values[1] == 23 && orphan_values[2] == 35);
    checks.check("orphan-sections-implicit-barrier", complete_on_return[0] && complete_on_return[team - 1]);
    checks.check("sections-explicit-empty-compound", past_empty_compound[0] && past_empty_compound[team - 1]);
    checks.check("parallel-sections-exactly-once",
                 combined_visits[0] == 1 && combined_visits[1] == 1 && combined_visits[2] == 1);
    checks.check("parallel-sections-shared-results",
                 combined_values[0] == 30 && combined_values[1] == 35 && combined_values[2] == 41);
    checks.check("parallel-sections-requested-team", sizes[0] == team && sizes[1] == team && sizes[2] == team);
    checks.report();
    return checks.passed() ? 0 : 1;
}
