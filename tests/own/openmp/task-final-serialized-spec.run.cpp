// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=spec
// TIMEOUT: 30
// CHECKS: serialized-final-team serialized-final-implicit-state serialized-final-plain-child-state serialized-final-false-child-state serialized-final-caller-restored serialized-final-initial-nonfinal

// The parallel region generates a new implicit task even when it is serialized.
constexpr int expected_serialized_final = 0;
#include "task-final-serialized.h"
