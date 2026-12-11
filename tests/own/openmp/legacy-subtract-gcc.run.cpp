// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=gcc
// TIMEOUT: 30
// CHECKS: subtract-combined-adds-negative-partials subtract-standalone-zero-private-identity subtract-standalone-adds-positive-partial subtract-generic-adds-mixed-partials subtract-empty-preserves-originals subtract-results-visible-before-resume

#include "legacy-subtract-reduction.h"
