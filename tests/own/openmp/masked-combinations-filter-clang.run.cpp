// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: parallel-masked-filter masked-taskloop-filter-mode parallel-masked-taskloop-filter-mode

#include "masked-combinations-filter.h"

int main() { return check_filter(true); }
