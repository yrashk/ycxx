// N3096 6.5.16. The compatible declaration preserves const.
#include "types.h"
const Reading fixed;
extern const struct Meter fixed;
void bad(void)
{
    fixed.value = 4;
}
//! error[ycxx]@7:11
//! error[gcc]@7:17
//! error[clang]@7:17
