// N3096 6.5.16.1. Compatible structure types cannot excuse losing const.
// FLAGS: -pedantic-errors
#include "api.h"
int drop(const struct Pair *source)
{
    struct Pair { int x; int y; };
    struct Pair *local = source;
    return local->x;
}
//! error[ycxx]@7:26
//! error[gcc]@7:26
//! error[clang]@7:18
