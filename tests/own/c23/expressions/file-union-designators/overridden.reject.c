// N3096 6.6 and 6.7.10. The replaced member still requires a constant expression.
// FLAGS: -pedantic-errors
// XFAIL: clang #4887 Clang accepts the overridden nonconstant initializer.
#include "api.h"
int source = 97;
union Pair bad = {.right = source, .left = 101};
//! error@6:28
