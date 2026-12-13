// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: nest-lock-depth nest-lock-team-contention nest-lock-owner nest-lock-reinitialize

#include "nest-lock-body.h"
