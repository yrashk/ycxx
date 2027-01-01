// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #4948 Clang selects int for the mixed result.
// EXIT: 0
#define EXPECT_INT 0
#include "selection.h"
