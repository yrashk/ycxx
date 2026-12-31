// N3096 6.5.2.2. The visible prototype requires a byte count.
#include "api.h"
Entry *bad(void) {
    return (Entry *)allocate();
}
//! error[ycxx]@4:30
//! error[gcc]@4:21
//! error[clang]@4:30
