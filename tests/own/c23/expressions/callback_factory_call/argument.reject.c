// N3096 6.5.2.2p2. The returned operation expects an integer.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p) {
    return pick()(p);
}
//! error@5:19
