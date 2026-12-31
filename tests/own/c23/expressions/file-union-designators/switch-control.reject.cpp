// [dcl.init.aggr]. C++ permits at most one explicit union member.
// FLAGS: -pedantic-errors
#include "api.h"
Pair bad = {.left = 5, .right = 7}; //! error
