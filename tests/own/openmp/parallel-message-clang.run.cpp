// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// CHECKS: parallel-message-exact-quiet parallel-message-relaxed-quiet parallel-message-warning parallel-message-fatal

#define PARALLEL_MESSAGE_CLANG
#include "parallel-message-body.h"
