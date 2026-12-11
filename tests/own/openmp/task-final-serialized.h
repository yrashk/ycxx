#include <omp.h>
#include "../coverage-checks.h"

struct SerializedState {
    int workers;
    int level;
    int active_levels;
    int implicit_final;
    int plain_child_final;
    int false_child_final;
};

void inspect_serialized_team(SerializedState& result) noexcept {
#pragma omp parallel num_threads(1)
    {
        int plain_child = -1;
        int false_child = -1;
        result.workers = omp_get_num_threads();
        result.level = omp_get_level();
        result.active_levels = omp_get_active_level();
        result.implicit_final = omp_in_final() != 0;
#pragma omp task shared(plain_child)
        plain_child = omp_in_final() != 0;
#pragma omp task final(false) shared(false_child)
        false_child = omp_in_final() != 0;
#pragma omp taskwait
        result.plain_child_final = plain_child;
        result.false_child_final = false_child;
    }
}

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(2);

    bool initial_nonfinal = omp_in_final() == 0;
    bool final_before = false;
    bool final_after = false;
    SerializedState nested{-1, -1, -1, -1, -1, -1};
#pragma omp parallel num_threads(1)
#pragma omp single
    {
#pragma omp task final(1) shared(nested, final_before, final_after)
        {
            final_before = omp_in_final() != 0;
            inspect_serialized_team(nested);
            final_after = omp_in_final() != 0;
        }
    }

    checks.check("serialized-final-team", nested.workers == 1 && nested.level == 2 && nested.active_levels == 0);
    checks.check("serialized-final-implicit-state", nested.implicit_final == expected_serialized_final);
    checks.check("serialized-final-plain-child-state", nested.plain_child_final == expected_serialized_final);
    checks.check("serialized-final-false-child-state", nested.false_child_final == expected_serialized_final);
    checks.check("serialized-final-caller-restored", final_before && final_after);
    checks.check("serialized-final-initial-nonfinal", initial_nonfinal && omp_in_final() == 0);
    checks.report();
    return checks.passed() ? 0 : 1;
}
