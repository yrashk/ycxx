// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec -DEXPECTED_EMPTY_INDEX=11
// CHECKS: simd-empty-index simd-empty-no-visits

#include "simd-empty-index.h"
