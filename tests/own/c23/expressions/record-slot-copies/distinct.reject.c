// N3096 6.2.7 and 6.5.16.1. The element's type differs from the destination.
#include "box.h"
struct Other { int key; int delta; };
int bad(struct Other *out, const struct Box *box) {
    *out = box->slots[0];
    return 0;
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:10
