// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental
// CHECKS: parallel-message-exact-quiet parallel-message-relaxed-quiet parallel-message-warning parallel-message-fatal

#include "parallel-message-body.h"
