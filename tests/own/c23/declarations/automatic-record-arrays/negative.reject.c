// N3096 6.7.6.2. A constant bound must be positive even without an initializer.
#include "api.h"
int bad(void) {
    Marker rows[-1];
    return 0;
}
//! error[ycxx]@4:17
//! error[gcc]@4:12
//! error[clang]@4:17
