// N3096 6.7.10. Positional initialization resumes inside a partially overridden copy.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #4934 Clang discards the earlier field patch when positional initialization resumes.
// EXIT: 0
#define EXPECT_Y 31
#include "restart.h"
