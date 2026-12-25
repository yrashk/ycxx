// [expr.assign]. A const cursor is not a modifiable lvalue.
#include "node.h"
int check(struct Node *start) {
    struct Node *const p = start;
    p = p->prev; //! error
    return p == 0;
}
