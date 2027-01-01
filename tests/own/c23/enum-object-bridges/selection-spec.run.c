// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #5002 Clang selects int in a mixed composite.
// EXIT: 0
#define EXPECT_INT 0
#include "selection.h"
