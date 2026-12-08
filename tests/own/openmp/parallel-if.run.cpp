// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec -DEXPECT_CLANG_SERIAL_TEAMS=0
// CHECKS: parallel-if-inactive parallel-if-active parallel-if-sections parallel-if-league parallel-if-restored

#include "parallel-if.h"
