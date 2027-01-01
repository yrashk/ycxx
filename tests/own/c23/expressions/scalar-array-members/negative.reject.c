// N3096 6.7.10. A negative index cannot name an array element.
#include "api.h"
struct Packet bad = {.buf = {[-1] = 1}};
//! error@3:31
