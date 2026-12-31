// N3096 6.2.1 and 6.5.4. The local record hides the scalar parameter.
#include "api.h"
void bad(void *ctx) {
    {
        Cell ctx = {7};
        Cell *p = (Cell *)ctx;
    }
}
//! error[ycxx]@6:27
//! error[gcc]@6:9
//! error[clang]@6:27
