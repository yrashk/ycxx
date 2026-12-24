// [expr.ref] and [expr.ass]. The nested pointer object is const.
#include "node.h"
int bad(const Node *p, Node *q) {
    p->data.links.left = q; //! error
    return 0;
}
