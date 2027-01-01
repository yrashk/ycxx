// N3096 6.2.7 and 6.7.6.1. The linked record must match in tag and members.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(struct Left *source)
{
    struct Left;
    struct Right;
    struct Left { struct Right *peer; int number; };
    struct Right { struct Left *owner; unsigned int weight; };
    struct Left *local = 0;
    local = source;
    return 0;
}
//! error[ycxx]@11:13
//! error[gcc]@11:11
//! error[clang]@11:11
