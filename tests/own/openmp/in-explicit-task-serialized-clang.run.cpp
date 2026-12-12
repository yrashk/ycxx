// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: explicit-task-initial-nested explicit-task-inactive-request explicit-task-inactive-inherited explicit-task-active-or-capped explicit-task-restore-after-team

#define YCXX_EXPLICIT_TASK_CLANG_MODE true
#include "in-explicit-task-serialized.h"
