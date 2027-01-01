// N3096 6.7.10. The union has one current member.
// FLAGS: -pedantic-errors
#include "api.h"
union Count bad = {43, 47};
//! error@4:24
