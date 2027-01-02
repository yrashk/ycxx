// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #5036 GCC clears the untouched members.
// EXIT: 0
#define EXPECT_X -43
#define EXPECT_Y 61
#include "partial.h"
