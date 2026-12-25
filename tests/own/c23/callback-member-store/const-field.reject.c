// N3096 6.3.2.1p1 and 6.5.16p2. The callback pointer itself is const.
#include "records.h"
typedef struct Locked { StoreCallback const alloc; } Locked;
int install_locked(Locked *slot) {
    slot->alloc = default_alloc;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:17
//! error[clang]@5:17
