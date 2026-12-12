// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// MATCH: undefined|undeclared|not declared

#include "sections-leading-alias-isolation.h"
