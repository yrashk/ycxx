// N3096 6.6 and 6.7.10. A stored integer is not a constant expression.
#include "api.h"
int source = 53;
union Count bad = {.value = source};
//! error@4:29
