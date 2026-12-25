// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: flatten-order flatten-unroll-tail flatten-empty-axis flatten-strided-axes

#include "host-flatten-body.h"
