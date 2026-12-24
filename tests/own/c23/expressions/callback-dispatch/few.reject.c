// N3220 6.5.3.3 and 6.7.7.4. The integer parameter is required.
#include "meter.h"
int bad(void) {
    struct Meter m = {17, add, 10};
    return m.step(&m);
}
//! error[ycxx]@5:21
//! error[gcc]@5:12
//! error[clang]@5:21
