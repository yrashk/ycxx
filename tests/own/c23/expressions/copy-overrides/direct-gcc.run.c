// N3096 6.7.10 and WG14 DR 413. Observe a direct patch to a copied subaggregate.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #4934 Clang retains the copied sibling and evaluates the producer.
// EXIT: 0
#define EXPECT_X 0
#define EXPECT_Y 0
#define EXPECT_CALLS 0
#include "direct.h"
