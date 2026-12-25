// N3220 6.5.3.4. The selected element has no member named gone.
#include "slot.h"
int clear(struct Slot *p, int i) {
    p[i].gone = 0;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:9
//! error[clang]@4:10
