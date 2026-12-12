// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: sections-data-copies sections-data-per-task-reuse sections-data-private-storage sections-data-restore sections-data-completion sections-data-task-capture

#include <omp.h>
#include "../coverage-checks.h"

void record_section_data(int section, int* ranks, int* values, bool* separate, int& amount,
                         float fraction, double offset, float& temporary, const int* original_amount,
                         const float* original_temporary) noexcept {
    ranks[section] = omp_get_thread_num();
    values[section] = amount++;
    temporary = 19.25f + section;
    separate[section] = &amount != original_amount && &temporary != original_temporary &&
                        fraction == 1.75f && offset == -2.125 && temporary == 19.25f + section;
}

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    const int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);

    int amount = 17;
    float fraction = 1.75f;
    double offset = -2.125;
    float temporary = -20.0f;
    int task_source = 31;
    int* original_amount = &amount;
    float* original_temporary = &temporary;
    int ranks[3] = {-1, -1, -1};
    int values[3]{};
    bool separate[3]{};
    bool restored[2]{};
    bool completed[2]{};
    int task_value = 0;

#pragma omp parallel
    {
#pragma omp sections firstprivate(amount, fraction) private(temporary) firstprivate(offset)
        {
            record_section_data(0, ranks, values, separate, amount, fraction, offset, temporary,
                                original_amount, original_temporary);
#pragma omp section
            record_section_data(1, ranks, values, separate, amount, fraction, offset, temporary,
                                original_amount, original_temporary);
#pragma omp section
            record_section_data(2, ranks, values, separate, amount, fraction, offset, temporary,
                                original_amount, original_temporary);
        }
        const int rank = omp_get_thread_num();
        completed[rank] = ranks[0] >= 0 && ranks[1] >= 0 && ranks[2] >= 0;
        restored[rank] = &amount == original_amount && &temporary == original_temporary &&
                         amount == 17 && fraction == 1.75f && offset == -2.125 && temporary == -20.0f;
#pragma omp sections nowait firstprivate(task_source)
        {
#pragma omp section
            {
#pragma omp task if(0)
                {
                    ++task_source;
                    task_value = task_source;
                }
            }
        }
    }

    int executions[2]{};
    int sum = 0;
    bool copied = true;
    for (int sequence = 0; sequence < 3; ++sequence) {
        copied = copied && ranks[sequence] >= 0 && ranks[sequence] < team &&
                 values[sequence] >= 17 && values[sequence] <= 19;
        if (ranks[sequence] >= 0 && ranks[sequence] < team) ++executions[ranks[sequence]];
        sum += values[sequence];
    }
    const int expected = 3 * 17 + executions[0] * (executions[0] - 1) / 2 +
                                  executions[1] * (executions[1] - 1) / 2;
    checks.check("sections-data-copies", copied && executions[0] + executions[1] == 3);
    checks.check("sections-data-per-task-reuse", sum == expected);
    checks.check("sections-data-private-storage", separate[0] && separate[1] && separate[2]);
    checks.check("sections-data-restore", restored[0] && restored[team - 1]);
    checks.check("sections-data-completion", completed[0] && completed[team - 1]);
    checks.check("sections-data-task-capture", task_value == 32 && task_source == 31);
    checks.report();
    return checks.passed() ? 0 : 1;
}
