// N3096 6.7.10. A later designator cannot supply a missing initializer.
#include "api.h"
union Pair bad = {.right = , .left = 103};
//! error@3:28
