// N3096 6.7.10 and WG14 DR 413. Observe a direct patch to a copied subaggregate.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4934 GCC clears the copied sibling and omits the producer.
// EXIT: 0
#define EXPECT_X 11
#define EXPECT_Y 13
#define EXPECT_CALLS 1
#include "direct.h"
