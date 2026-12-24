// N3220 6.5.3.4 and 6.5.17.1. Const propagates through both dot selections.
#include "node.h"
int bad(const struct Node *p, struct Node *q) {
    p->data.links.left = q;
    return 0;
}
//! error[ycxx]@4:19
//! error[gcc]@4:24
//! error[clang]@4:24
