// N3096 6.10, 7.2p1 and 7.2.1.1. Each inclusion samples the current NDEBUG.
// REQUIRES: linux
// PARITY: by design: Linux glibc assert expansion
// FLAGS: -pedantic-errors -D_POSIX_C_SOURCE=200809L
// EXIT: 0
#include "checks.h"
