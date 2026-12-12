// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: empty-index-no-visits empty-index-exclusive empty-index-inclusive

constexpr int expected_exclusive = -73;
constexpr int expected_inclusive = 46;
#include "lastprivate-index-empty.h"
