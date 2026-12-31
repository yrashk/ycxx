// N3096 6.2.1 and 6.5.4. The parameter hides the typedef in the cast.
#include "api.h"
void bad(int Action, int code) {
    send((Action)code);
//! error[ycxx]@4:11
//! error[gcc]@4:18
//! error[clang]@4:18
}
