// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: strict-exact-size strict-compat-capped-size strict-serialized-if strict-unsatisfied-request

#define STRICT_CLANG
#include "parallel-strict-body.h"
