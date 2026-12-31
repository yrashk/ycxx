// N3096 6.5.16.1 and 6.8.6.4. The return conversion would drop const.
// FLAGS: -pedantic-errors
#include "api.h"
Entry *bad(void) {
    return (const Entry *)allocate(sizeof(Entry));
}
//! error[ycxx]@5:13
//! error[gcc]@5:12
//! error[clang]@5:12
