// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: fuse-predeclared-shared-index fuse-apply-and-looprange fuse-predeclared-empty

#define FUSE_INDEX_CLANG
#include "fuse-index-body.h"
