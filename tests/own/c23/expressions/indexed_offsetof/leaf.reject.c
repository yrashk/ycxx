// N3096 6.5.2.3 and 7.21. The element has no member named marker.
#include "shelf.h"
enum { Bad = __builtin_offsetof(Rack, ticks[1].marker) };
//! error[ycxx]@3:48
//! error[gcc]@3:44
//! error[clang]@3:14
