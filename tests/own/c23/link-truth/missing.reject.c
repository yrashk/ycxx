// N3096 6.5.2.3 and 6.5.13. A guard cannot supply a missing member.
#include "node.h"
int check(struct Node *start) {
    struct Node *p = start;
    return p && p->prev && p->prev->other;
}
//! error[ycxx]@5:37
//! error[gcc]@5:35
//! error[clang]@5:37
