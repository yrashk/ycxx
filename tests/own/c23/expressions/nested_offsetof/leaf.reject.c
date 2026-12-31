// N3096 6.5.2.3 and 7.21. status belongs to the containing site, not its grid.
#include "packet.h"
enum { Bad = __builtin_offsetof(Packet, site.grid.status) };
//! error[ycxx]@3:51
//! error[gcc]@3:14
//! error[clang]@3:14
