// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4948 GCC retains the enum for the mixed result.
// EXIT: 0
#define EXPECT_INT 1
#include "selection.h"
