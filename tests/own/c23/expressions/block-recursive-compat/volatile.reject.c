// N3096 6.2.7 and 6.5.16.1. The link and the member after it must both match.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(struct Node *source)
{
    struct Node { volatile struct Node *next; int key; };
    struct Node *local = 0;
    local = source;
    return 0;
}
//! error[ycxx]@8:13
//! error[gcc]@8:11
//! error[clang]@8:11
