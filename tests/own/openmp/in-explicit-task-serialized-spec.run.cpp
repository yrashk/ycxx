// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: explicit-task-initial-nested explicit-task-inactive-request explicit-task-inactive-inherited explicit-task-active-or-capped explicit-task-restore-after-team

#define YCXX_EXPLICIT_TASK_CLANG_MODE false
#include "in-explicit-task-serialized.h"
