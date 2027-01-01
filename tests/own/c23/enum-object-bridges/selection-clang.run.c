// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #5002 GCC keeps the enum in a mixed composite.
// EXIT: 0
#define EXPECT_INT 1
#include "selection.h"
