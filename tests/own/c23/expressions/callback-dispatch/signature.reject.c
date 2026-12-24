// N3220 6.5.10 and 6.7.7.4. Function decay preserves the incompatible parameter list.
#include "meter.h"
int wrong(struct Meter *m);
int bad(void) {
    struct Meter m = {17, add, 10};
    return m.step != wrong;
}
//! error[ycxx]@6:22
//! error[gcc]@6:19
//! error[clang]@6:19
