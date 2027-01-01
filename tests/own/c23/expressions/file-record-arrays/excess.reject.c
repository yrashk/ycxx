// N3096 6.7.10. The third row exceeds the fixed bound.
// FLAGS: -pedantic-errors
#include "pair.h"
static struct P rows[2] = {{1, 2}, {3, 4}, {5, 6}};
//! error@4:44
