// N3096 6.5.16.1p1 and 6.7.6.3p6,14. Array adjustment retains the element qualifier.
#include "records.h"
int mutable_alloc(unsigned char *bytes, int count, int scale);
int install_callback(SlotRef slot) {
    slot->alloc = mutable_alloc;
    return 0;
}
//! error[ycxx]@5:19
//! error[gcc]@5:17
//! error[clang]@5:17
