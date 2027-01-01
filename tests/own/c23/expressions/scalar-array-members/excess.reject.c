// N3096 6.7.10. A fourth braced element cannot spill into end.
// FLAGS: -pedantic-errors
#include "api.h"
struct Packet bad = {.buf = {1, 2, 3, 4}};
//! error@4:39
