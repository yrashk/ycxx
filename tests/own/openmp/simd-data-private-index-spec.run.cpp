// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec -DEXPECTED_PRIVATE_INDEX=77
// CHECKS: simd-data-explicit-private-index simd-data-explicit-private-empty

#include "simd-data-private-index.h"
