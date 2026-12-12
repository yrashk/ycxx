// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: stripe-strided-order stripe-rectangular-order stripe-small-and-empty

#include "host-stripe-body.h"
