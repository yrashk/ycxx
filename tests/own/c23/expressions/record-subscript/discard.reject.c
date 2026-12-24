// N3220 6.5.4.2, 6.5.17.2 and 6.7.11. The element retains the pointee qualifier.
#include "record.h"
int check(const Entry *p) {
    Entry *slot = &p[1];
    return slot == p;
}
//! error[ycxx]@4:19
//! error[gcc]@4:19
//! error[clang]@4:12
