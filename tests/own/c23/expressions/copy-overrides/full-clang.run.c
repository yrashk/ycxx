// N3096 6.7.10. Patching both fields separately leaves the same values in all modes.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4934 GCC omits the producer before both field patches.
// EXIT: 0
#define EXPECT_CALLS 1
#include "full.h"
