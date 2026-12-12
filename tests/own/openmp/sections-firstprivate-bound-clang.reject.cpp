// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang
// MATCH: requires a firstprivate sections variable to be shared

#include "sections-firstprivate-bound.h"
