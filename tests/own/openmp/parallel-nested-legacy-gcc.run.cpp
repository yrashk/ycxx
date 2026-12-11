// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: legacy-nested-disable legacy-nested-enable legacy-nested-existing-level

#define YCXX_TEST_GCC_NESTED
#include "parallel-nested-legacy.h"
