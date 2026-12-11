// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// TIMEOUT: 30
// CHECKS: task-final-initial-and-implicit task-final-positive-literal task-final-zero-literal task-final-bool-literal task-final-int-condition task-final-bool-condition task-final-independent-if-false task-final-with-if-and-depend

#include <omp.h>
#include "../coverage-checks.h"

void publish(int& marker, int value) noexcept {
#pragma omp atomic write relaxed
    marker = value;
}

int observe(int& marker) noexcept {
    int value = 0;
#pragma omp atomic read relaxed
    value = marker;
    return value;
}

int main() {
    ycxx_test::Checks<8> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    omp_set_num_threads(omp_get_thread_limit() >= 2 ? 2 : 1);

    bool initial_nonfinal = omp_in_final() == 0;
    bool implicit_nonfinal = false;
    int positive = -1;
    int zero = -1;
    int boolean = -1;
    int named_int[2]{-1, -1};
    int named_bool[2]{-1, -1};
    int plain_if = -1;
    int immediate_plain_if = -1;
    int key = 0;
    int predecessor = 0;
    int dependent = 0;
    int immediate_dependent = 0;
#pragma omp parallel
#pragma omp single
    {
        implicit_nonfinal = omp_in_final() == 0;
#pragma omp task final(7) shared(positive)
        positive = omp_in_final() != 0;
#pragma omp task final(0) shared(zero)
        zero = omp_in_final() != 0;
#pragma omp task final(true) shared(boolean)
        boolean = omp_in_final() != 0;

        int integer_condition = 9;
#pragma omp task final(integer_condition) shared(named_int)
        named_int[0] = omp_in_final() != 0;
        integer_condition = 0;
#pragma omp task final(integer_condition) shared(named_int)
        named_int[1] = omp_in_final() != 0;

        bool bool_condition = false;
#pragma omp task final(bool_condition) shared(named_bool)
        named_bool[0] = omp_in_final() != 0;
        bool_condition = true;
#pragma omp task final(bool_condition) shared(named_bool)
        named_bool[1] = omp_in_final() != 0;

#pragma omp task if(false) shared(plain_if)
        publish(plain_if, omp_in_final() != 0);
        immediate_plain_if = observe(plain_if);

#pragma omp task depend(out: key) shared(predecessor)
        publish(predecessor, 31);
#pragma omp task if(0) final(true) depend(inout: key) shared(predecessor, dependent)
        {
            if (omp_in_final() && observe(predecessor) == 31)
                publish(dependent, 47);
        }
        immediate_dependent = observe(dependent);
    }
    checks.check("task-final-initial-and-implicit", initial_nonfinal && implicit_nonfinal && omp_in_final() == 0);
    checks.check("task-final-positive-literal", positive == 1);
    checks.check("task-final-zero-literal", zero == 0);
    checks.check("task-final-bool-literal", boolean == 1);
    checks.check("task-final-int-condition", named_int[0] == 1 && named_int[1] == 0);
    checks.check("task-final-bool-condition", named_bool[0] == 0 && named_bool[1] == 1);
    checks.check("task-final-independent-if-false", immediate_plain_if == 0);
    checks.check("task-final-with-if-and-depend", immediate_dependent == 47);
    checks.report();
    return checks.passed() ? 0 : 1;
}
