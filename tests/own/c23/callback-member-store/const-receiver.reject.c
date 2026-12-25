// N3096 6.5.2.3p4 and 6.5.16p2. Access through a pointer to const makes the field const.
#include "records.h"
int install_readonly(ReadSlotRef slot) {
    if (!slot->alloc)
        slot->alloc = default_alloc;
    return 0;
}
//! error[ycxx]@5:15
//! error[gcc]@5:21
//! error[clang]@5:21
