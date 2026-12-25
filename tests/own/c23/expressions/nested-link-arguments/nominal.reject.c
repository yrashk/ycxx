// N3220 6.2.7 and 6.5.3.3. The child has a different tag.
#include "node.h"
struct Other { int leaf; union Payload payload; };
int revise(struct Other *p);
int invalid(struct Node *p) {
    return revise(p->payload.edges.first);
}
//! error[ycxx]@6:19
//! error[gcc]@6:35
//! error[clang]@6:19
