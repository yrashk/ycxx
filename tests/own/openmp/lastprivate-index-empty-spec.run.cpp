// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: empty-index-no-visits empty-index-exclusive empty-index-inclusive

// The canonical loop initializer assigns the index even when the test fails.
constexpr int expected_exclusive = 7;
constexpr int expected_inclusive = 9;
#include "lastprivate-index-empty.h"
