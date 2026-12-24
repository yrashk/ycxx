// N3096 6.5.16. A const pointer cannot be reassigned.
#include "node.h"
int check(struct Node *start) {
    struct Node *const p = start;
    p = p->prev;
    return p == 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:7
//! error[clang]@5:7
