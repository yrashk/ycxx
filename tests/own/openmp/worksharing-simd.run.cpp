// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: parallel-for-simd-visits parallel-for-simd-atomic parallel-for-simd-index for-simd-private-reduction for-simd-collapse-visits for-simd-collapse-indices

#include <omp.h>
#include "../coverage-checks.h"

int collapsed(double* output) {
    int i = -31, j = -47;
    double temporary = 10;
#pragma omp for simd collapse(2) private(temporary)
    for (i = 0; i < 3; ++i) {
        for (j = 0; j < 4; ++j) {
            temporary = (4 * i + j) * 0.5;
            output[4 * i + j] += temporary + 1;
        }
    }
    if (temporary != 10) return -1;
    if (i == 3 && j == 4) return 1;
    return i == -31 && j == -47 ? 0 : -1;
}

int main() {
    ycxx_test::Checks<6> checks;
    omp_set_dynamic(0);
    int i = 203;
    int visits[12]{};
    int total = 0;
#pragma omp parallel for simd num_threads(2) schedule(static, 2) shared(visits, total)
    for (i = 0; i < 12; ++i) {
        ++visits[i];
#pragma omp atomic update
        total += i + 1;
    }
    bool once = true;
    for (int j = 0; j < 12; ++j) once = once && visits[j] == 1;
    checks.check("parallel-for-simd-visits", once);
    checks.check("parallel-for-simd-atomic", total == 78);
    checks.check("parallel-for-simd-index", i == 12);

    int sum = 5;
    int temp = 103;
    double matrix[12]{};
    int index_results[2]{};
#pragma omp parallel num_threads(2)
    {
#pragma omp for simd private(temp) reduction(+:sum)
        for (int j = 0; j < 12; ++j) {
            temp = 2 * j + 1;
            sum += temp;
        }
        const int lane_result = collapsed(matrix);
        index_results[omp_get_thread_num()] = lane_result;
    }
    checks.check("for-simd-private-reduction", sum == 149 && temp == 103);
    bool cells = true;
    for (int j = 0; j < 12; ++j) cells = cells && matrix[j] == 1.0 + 0.5 * j;
    checks.check("for-simd-collapse-visits", cells);
    checks.check("for-simd-collapse-indices", index_results[0] >= 0 && index_results[1] >= 0 &&
                 index_results[0] + index_results[1] == 1);
    checks.report();
    return checks.passed() ? 0 : 1;
}
