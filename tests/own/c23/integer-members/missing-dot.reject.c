// N3096 6.5.2.3. A stored key does not make another member visible.
#include "entry.h"
int read_entry(void) {
    struct Entry item;
    item.key = 7;
    return item.other + item.key;
}
//! error[ycxx]@6:17
//! error[gcc]@6:16
//! error[clang]@6:17
