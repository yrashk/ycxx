// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// TIMEOUT: 30
// CHECKS: parallel-master-primary master-taskloop-completion parallel-master-taskloop-completion

#include "masked-master.h"

int main() { return check_master(); }
