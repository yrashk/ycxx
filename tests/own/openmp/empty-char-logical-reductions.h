#include <omp.h>
#include "../coverage-checks.h"

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    omp_set_max_active_levels(1);
    int limit = omp_get_thread_limit();
    int team = limit < 3 ? limit : 3;
    omp_set_num_threads(team);

    char for_all = 18;
    char for_any = 24;
    char loop_all = 32;
    char loop_any = 42;
    const char expected_for_all = preserve_empty_logical ? 18 : 1;
    const char expected_for_any = preserve_empty_logical ? 24 : 1;
    const char expected_loop_all = preserve_empty_logical ? 32 : 1;
    const char expected_loop_any = preserve_empty_logical ? 42 : 1;
    int bound = 0;
    int visits[3]{};
    bool visible[3]{};
#pragma omp parallel
    {
        int rank = omp_get_thread_num();
#pragma omp for schedule(static, 1) reduction(&&:for_all)
        for (int index = 0; index < bound; ++index) {
            ++visits[rank];
            for_all = for_all && index > 0;
        }
        bool complete = for_all == expected_for_all;
#pragma omp for schedule(static, 1) reduction(||:for_any)
        for (int index = 0; index < bound; ++index) {
            ++visits[rank];
            for_any = for_any || index > 0;
        }
        complete = (for_any == expected_for_any) && complete;
#pragma omp loop bind(parallel) reduction(&&:loop_all)
        for (int index = 0; index < bound; ++index) {
            ++visits[rank];
            loop_all = loop_all && index > 0;
        }
        complete = (loop_all == expected_loop_all) && complete;
#pragma omp loop bind(parallel) reduction(||:loop_any)
        for (int index = 0; index < bound; ++index) {
            ++visits[rank];
            loop_any = loop_any || index > 0;
        }
        complete = (loop_any == expected_loop_any) && complete;
        if (rank >= 0 && rank < 3)
            visible[rank] = complete && omp_get_num_threads() == team;
    }

    bool all_visible = true;
    for (int rank = 0; rank < team; ++rank)
        all_visible = all_visible && visible[rank];
    checks.check("for-empty-char-and", for_all == expected_for_all);
    checks.check("for-empty-char-or", for_any == expected_for_any);
    checks.check("loop-empty-char-and", loop_all == expected_loop_all);
    checks.check("loop-empty-char-or", loop_any == expected_loop_any);
    checks.check("empty-char-zero-visits", visits[0] == 0 && visits[1] == 0 && visits[2] == 0);
    checks.check("empty-char-completion", all_visible);
    checks.report();
    return checks.passed() ? 0 : 1;
}
