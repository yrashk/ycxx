// N3096 6.2.1 and 6.5.2.1p1. The pointer parameter hides the integer constant.
#include "api.h"
void bad(short *p, int *Capacity) {
    p[Capacity] = 23; //! error:6
}
