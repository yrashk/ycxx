// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: order-concurrent-combined-atomic order-concurrent-workshare-atomic

#include "for-order-atomic.h"
