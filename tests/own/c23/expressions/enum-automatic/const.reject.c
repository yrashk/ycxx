// N3096 6.3.2.1 and 6.5.16p2. A first assignment still requires a modifiable lvalue.
#include "api.h"
int bad(void) {
    const Delivery value;
    value = Sent;
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:11
//! error[clang]@5:11
