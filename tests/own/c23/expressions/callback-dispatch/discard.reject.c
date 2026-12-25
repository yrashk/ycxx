// N3220 6.5.3.3 and 6.5.17.2. The callback expects a mutable receiver.
#include "meter.h"
int bad(const struct Meter *p) {
    struct Meter m = {17, add, 10};
    return m.step(p, 1); //! error:19
}
