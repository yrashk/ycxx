// N3096 6.2.7 and 6.5.16.1. Reversing members breaks pointer assignment.
// FLAGS: -pedantic-errors
#include "api.h"
int order(struct Pair *source)
{
    struct Pair { int y; int x; };
    struct Pair *local = 0;
    local = source;
    return local->x;
}
//! error[ycxx]@8:13
//! error[gcc]@8:11
//! error[clang]@8:11
