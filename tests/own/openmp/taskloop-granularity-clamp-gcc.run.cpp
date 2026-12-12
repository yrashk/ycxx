// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: taskloop-gcc-clamp-grainsize taskloop-gcc-clamp-num-tasks

#include "taskloop-granularity-clamp.h"
