// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: taskloop-index-original taskloop-index-nested-task taskloop-index-visits taskloop-index-lastprivate taskloop-index-lastprivate-empty

#define YCXX_TASKLOOP_EMPTY_INDEX 95
#include "taskloop-predeclared-index.h"
