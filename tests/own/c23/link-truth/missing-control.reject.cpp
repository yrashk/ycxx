// [expr.ref]. The final receiver has no such member.
#include "node.h"
int check(Node *p) {
    return p && p->prev && p->prev->other; //! error
}
