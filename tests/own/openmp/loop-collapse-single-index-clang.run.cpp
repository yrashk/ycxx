// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: collapse-single-list-visits collapse-outer-only-listed-index collapse-outer-only-unlisted-index collapse-inner-only-listed-index collapse-inner-only-unlisted-index

constexpr bool copy_both_indices = false;
#include "loop-collapse-single-index.h"
