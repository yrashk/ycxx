// N3096 6.5.3.4. The pointed-to type has no definition here.
#include "api.h"
struct Ticket *bad(void) {
    return (struct Ticket *)allocate(sizeof(struct Ticket));
}
//! error[ycxx]@4:45
//! error[gcc]@4:45
//! error[clang]@4:38
