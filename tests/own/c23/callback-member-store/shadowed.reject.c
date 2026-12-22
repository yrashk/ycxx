// N3096 6.2.1p4,7 and 6.5.16.1p1. The parameter hides the visible function.
#include "records.h"
int install_shadow(SlotRef slot, int default_alloc) {
    slot->alloc = default_alloc;
    return 0;
}
//! error[ycxx]@4:19
//! error[gcc]@4:17
//! error[clang]@4:17
