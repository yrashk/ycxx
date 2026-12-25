// [expr.eq]. Neither pointer converts to the other.
#include "node.h"
struct Other { int key; Node *next; };
int bad(Other *q, Node *p) {
    return q == &p[1]; //! error
}
