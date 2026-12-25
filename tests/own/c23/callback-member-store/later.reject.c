// N3096 6.2.1p7 and 6.5.1p2. The function is not declared at the assignment.
#include "records.h"
int install_callback(SlotRef slot) {
    slot->alloc = later_alloc;
    return 0;
}
int later_alloc(const unsigned char *, int, int);
//! error[ycxx]@4:19
//! error[gcc]@4:19
//! error[clang]@4:19
