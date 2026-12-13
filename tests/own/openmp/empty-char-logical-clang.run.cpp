// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: for-empty-char-and for-empty-char-or loop-empty-char-and loop-empty-char-or empty-char-zero-visits empty-char-completion

constexpr bool preserve_empty_logical = true;
#include "empty-char-logical-reductions.h"
