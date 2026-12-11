// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// MATCH: conflicting firstprivate data-sharing list entries

#include "sections-firstprivate-duplicate.h"
