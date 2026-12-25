// N3220 6.2.7 and 6.5.17.2. The pointer has an incompatible target.
#include "node.h"
struct Other { int prefix; union Payload data; int suffix; };
int bad(struct Node *p, struct Other *q) {
    p->data.links.right = q;
    return 0;
}
//! error[ycxx]@5:27
//! error[gcc]@5:25
//! error[clang]@5:25
