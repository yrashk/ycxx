#include "bounds.h"
void bad(int *out) { { enum { Hidden = 3 }; *out = Hidden; } if (Hidden) *out = 0; }
// [basic.scope.block]. The second use is outside the block.
//! error@2:66
