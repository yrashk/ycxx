// N3096 6.2.1 and 6.5.2.2. The visible object is an integer.
#include "api.h"
int bad(int active) {
    return active(9);
}
//! error[ycxx]@4:12
//! error[gcc]@4:12
//! error[clang]@4:18
