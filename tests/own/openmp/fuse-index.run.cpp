// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: fuse-predeclared-shared-index fuse-apply-and-looprange fuse-predeclared-empty

#include "fuse-index-body.h"
