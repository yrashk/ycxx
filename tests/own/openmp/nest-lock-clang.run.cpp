// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: nest-lock-depth nest-lock-team-contention nest-lock-owner nest-lock-reinitialize

#define NEST_LOCK_CLANG
#include "nest-lock-body.h"
