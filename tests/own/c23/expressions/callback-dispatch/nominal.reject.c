// N3220 6.2.7 and 6.5.3.3. The first parameter requires a Meter address.
#include "meter.h"
struct Other { int guard; Handler step; int total; };
int bad(void) {
    struct Other m = {17, add, 10};
    return m.step(&m, 1); //! error:19
}
