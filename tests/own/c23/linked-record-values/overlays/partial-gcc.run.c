// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #5036 Clang retains the untouched members.
// EXIT: 0
#define EXPECT_X 0
#define EXPECT_Y 0
#include "partial.h"
