// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: fuse-unequal-lengths fuse-selected-range fuse-empty-and-strided

#define FUSE_GCC
#include "host-fuse-body.h"
