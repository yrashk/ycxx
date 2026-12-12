// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// CHECKS: taskloop-explicit-relaxed-grain taskloop-explicit-relaxed-count

#include "taskloop-granularity-relaxed.h"
