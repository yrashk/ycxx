// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// CHECKS: stripe-strided-order stripe-rectangular-order stripe-small-and-empty

#define STRIPE_GCC
#include "host-stripe-body.h"
