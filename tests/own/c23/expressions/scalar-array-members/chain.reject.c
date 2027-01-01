// N3096 6.7.10. A scalar array element has no named subobject.
#include "api.h"
struct Packet bad = {.buf[1].bogus = 7};
//! error[ycxx]@3:29
//! error[gcc]@3:22
//! error[clang]@3:29
