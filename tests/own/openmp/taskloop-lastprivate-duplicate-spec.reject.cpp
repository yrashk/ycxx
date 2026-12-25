// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// MATCH: lastprivate variable may only be listed once

#include "taskloop-lastprivate-duplicate.h"
