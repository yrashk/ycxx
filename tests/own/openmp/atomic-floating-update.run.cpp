// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: float-compound-add mixed-float-compound-subtract float-assignment-add float-assignment-reversed-add
// CHECKS: float-assignment-subtract mixed-double-compound-add double-compound-subtract double-assignment-add
// CHECKS: double-assignment-reversed-add double-assignment-subtract indexed-locator-once compound-operand-once
// CHECKS: indexed-assignment-value assignment-operand-once contended-team contended-float-total contended-double-total

#include <omp.h>
#include "../coverage-checks.h"

constexpr int rounds = 8192;

int counted_index(int& calls) noexcept {
    ++calls;
    return 1;
}

float counted_float(int& calls) noexcept {
    ++calls;
    return 1.5f;
}

double counted_double(int& calls) noexcept {
    ++calls;
    return 2.25;
}

int main() {
    ycxx_test::Checks<17> checks;
    float float_value = 2.0f;
#pragma omp atomic
    float_value += 1.5f;
    checks.check("float-compound-add", float_value == 3.5f);

    float_value = 16777216.0f;
    double subtractend = 16777217.0;
#pragma omp atomic update seq_cst
    float_value -= subtractend;
    // The subtraction uses double precision before assigning back to float.
    checks.check("mixed-float-compound-subtract", float_value == -1.0f);

    float_value = 2.0f;
#pragma omp atomic update relaxed
    float_value = float_value + 0.5f;
    checks.check("float-assignment-add", float_value == 2.5f);

    float_value = 3.0f;
#pragma omp atomic update release
    float_value = 0.25f + float_value;
    checks.check("float-assignment-reversed-add", float_value == 3.25f);

    float_value = 4.0f;
#pragma omp atomic update
    float_value = float_value - 1.25f;
    checks.check("float-assignment-subtract", float_value == 2.75f);

    double double_value = 16777217.0;
    float addend = 0.5f;
#pragma omp atomic update
    double_value += addend;
    checks.check("mixed-double-compound-add", double_value == 16777217.5);

    double_value = 8.0;
#pragma omp atomic update release
    double_value -= 2.25;
    checks.check("double-compound-subtract", double_value == 5.75);

    double_value = 7.25;
#pragma omp atomic update seq_cst
    double_value = double_value + 2.75;
    checks.check("double-assignment-add", double_value == 10.0);

    double_value = 10.0;
#pragma omp atomic
    double_value = 0.5 + double_value;
    checks.check("double-assignment-reversed-add", double_value == 10.5);

    double_value = 10.5;
#pragma omp atomic update relaxed
    double_value = double_value - 3.5;
    checks.check("double-assignment-subtract", double_value == 7.0);

    float compound_slots[2] = {4.0f, 6.0f};
    int index_calls = 0;
    int compound_calls = 0;
#pragma omp atomic update
    compound_slots[counted_index(index_calls)] += counted_float(compound_calls);
    checks.check("indexed-locator-once", index_calls == 1 && compound_slots[0] == 4.0f && compound_slots[1] == 7.5f);
    checks.check("compound-operand-once", compound_calls == 1);

    double assignment_slots[2] = {5.0, 9.0};
    int index = 1;
    int assignment_calls = 0;
#pragma omp atomic update
    assignment_slots[index] = counted_double(assignment_calls) + assignment_slots[index];
    checks.check("indexed-assignment-value", assignment_slots[0] == 5.0 && assignment_slots[1] == 11.25);
    checks.check("assignment-operand-once", assignment_calls == 1);

    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int team = omp_get_thread_limit() >= 2 ? 2 : 1;
    omp_set_num_threads(team);
    float shared_float = 2.0f;
    double shared_double = 64.0;
    bool context[2] = {};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
        if (rank >= 0 && rank < team)
            context[rank] = omp_get_num_threads() == team && omp_get_level() == 1;
#pragma omp barrier
        for (int i = 0; i < rounds; ++i) {
#pragma omp atomic update relaxed
            shared_float += 0.5f;
#pragma omp atomic update
            shared_double = shared_double - 0.25;
        }
    }
    checks.check("contended-team", context[0] && context[team - 1]);
    checks.check("contended-float-total", shared_float == 2.0f + 0.5f * rounds * team);
    checks.check("contended-double-total", shared_double == 64.0 - 0.25 * rounds * team);
    checks.report();
    return checks.passed() ? 0 : 1;
}
