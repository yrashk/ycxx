// N3096 6.7.10. The outer designator must name an existing element.
#include "api.h"
struct Packet bad = {.buf[3] = 1};
//! error@3:27
