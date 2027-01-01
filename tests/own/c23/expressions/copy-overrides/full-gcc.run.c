// N3096 6.7.10. Patching both fields separately leaves the same values in all modes.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #4934 Clang evaluates the producer before both field patches.
// EXIT: 0
#define EXPECT_CALLS 0
#include "full.h"
