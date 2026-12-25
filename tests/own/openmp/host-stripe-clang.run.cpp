// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: stripe-strided-order stripe-rectangular-order stripe-small-and-empty

#define STRIPE_CLANG
#include "host-stripe-body.h"
