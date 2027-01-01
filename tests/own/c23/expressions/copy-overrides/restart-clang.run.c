// N3096 6.7.10. Positional initialization resumes inside a partially overridden copy.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4934 GCC preserves the earlier field patch when positional initialization resumes.
// EXIT: 0
#define EXPECT_Y 0
#include "restart.h"
