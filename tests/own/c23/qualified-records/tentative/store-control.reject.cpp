// [expr.ass] A member of a const object is not modifiable.
#include "types.h"
const Reading fixed = { 0 };
void bad()
{
    fixed.value = 4;
}
//! error@6:17
