// N3096 6.5.16p2. A null pointer conversion still requires a writable destination.
#include "api.h"
void bad(const struct Slot *p) {
    p->action = nullptr;
}
//! error[ycxx]@4:8
//! error[gcc]@4:15
//! error[clang]@4:15
