#include "bounds.h"
void bad(int *out) { { enum { Hidden = 3 }; *out = Hidden; } if (Hidden) *out = 0; }
// N3096 6.2.1. Hidden leaves scope with the nested compound statement.
//! error@2:66
