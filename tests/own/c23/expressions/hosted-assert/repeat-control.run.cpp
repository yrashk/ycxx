// [assertions.assert]. Check the Linux header in C++ mode too.
// REQUIRES: linux
// PARITY: by design: Linux glibc assert expansion
// FLAGS: -pedantic-errors -D_POSIX_C_SOURCE=200809L
// EXIT: 0
#include "checks.h"
