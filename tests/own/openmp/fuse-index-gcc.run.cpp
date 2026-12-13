// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: fuse-predeclared-shared-index fuse-apply-and-looprange fuse-predeclared-empty

#define FUSE_INDEX_GCC
#include "fuse-index-body.h"
