// N3096 6.5.2.2. A different tag is incompatible despite matching fields.
#include "api.h"
struct Other { int base; int delta; };
int bad(void) {
    return accept_change((struct Other){5, 8});
}
//! error[ycxx]@5:26
//! error[gcc]@5:40
//! error[clang]@5:26
