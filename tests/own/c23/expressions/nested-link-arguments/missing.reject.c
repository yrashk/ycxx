// N3220 6.5.3.4. Payload has no member named links.
#include "node.h"
int invalid(struct Node *p) {
    return change(p->payload.links.first);
}
//! error[ycxx]@4:30
//! error[gcc]@4:29
//! error[clang]@4:30
