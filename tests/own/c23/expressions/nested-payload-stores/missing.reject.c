// N3220 6.5.3.4. The union has no member named pair.
#include "node.h"
int bad(struct Node *p) {
    p->data.pair.left = p;
    return 0;
}
//! error[ycxx]@4:13
//! error[gcc]@4:12
//! error[clang]@4:13
