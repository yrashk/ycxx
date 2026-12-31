// N3096 6.5.2.3 and 7.21. Only the outer record owns details.
#include "packet.h"
enum { Bad = __builtin_offsetof(Packet, site.details.count) };
//! error[ycxx]@3:46
//! error[gcc]@3:14
//! error[clang]@3:14
