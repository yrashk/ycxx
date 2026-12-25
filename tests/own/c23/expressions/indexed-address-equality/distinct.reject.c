// N3220 6.2.7 and 6.5.10. The pointed-to records have distinct tags.
// FLAGS: -pedantic-errors
#include "node.h"
struct Other { int key; struct Node *next; };
int bad(struct Other *q, struct Node *p) {
    return q == &p[1];
}
//! error[ycxx]@6:17
//! error[gcc]@6:14
//! error[clang]@6:14
