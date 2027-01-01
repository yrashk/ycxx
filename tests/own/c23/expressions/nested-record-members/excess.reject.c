// N3096 6.7.10. The third value cannot escape the nested braces.
// FLAGS: -pedantic-errors
#include "api.h"
struct Box bad = {.p = {17, 23, 29}};
//! error@4:33
