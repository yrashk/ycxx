// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: taskloop-mixed-firstprivate taskloop-mixed-lastprivate taskloop-mixed-reversed-clauses

#define YCXX_TASKLOOP_MIXED_COPY false
#include "taskloop-lastprivate-mixed.h"
