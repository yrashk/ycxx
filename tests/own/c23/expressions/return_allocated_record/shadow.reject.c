// N3096 6.2.1 and 6.5.2.2. The parameter hides the allocator.
#include "api.h"
Entry *bad(int allocate) {
    return (Entry *)allocate(sizeof(Entry));
}
//! error[ycxx]@4:21
//! error[gcc]@4:21
//! error[clang]@4:29
