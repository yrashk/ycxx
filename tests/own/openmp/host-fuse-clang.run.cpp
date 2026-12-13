// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: fuse-unequal-lengths fuse-selected-range fuse-empty-and-strided

#include "host-fuse-body.h"
