// REQUIRES: openmp-experimental linux-x86_64
// PARITY: #2723
// FLAGS: -fopenmp=experimental -fcompat=clang -DEXPECT_CLANG_TEAMS=1
// CHECKS: host-teams-upper-bound host-teams-explicit-count host-teams-nested-inquiries host-teams-thread-limit host-teams-restored

#include "host-teams.h"
