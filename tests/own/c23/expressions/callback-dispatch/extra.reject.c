// N3220 6.5.3.3 and 6.7.7.4. The prototype has no third parameter.
#include "meter.h"
int bad(void) {
    struct Meter m = {17, add, 10};
    return m.step(&m, 1, 2);
}
//! error[ycxx]@5:26
//! error[gcc]@5:12
//! error[clang]@5:26
