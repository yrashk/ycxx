// N3096 6.2.1 and 6.5.4. The parameter hides the typedef.
#include "api.h"
int bad(struct Handle *h, int Channel) {
    if (((Channel *)h->link)->phase == Ready)
        return 1;
    return 0;
}
//! error[ycxx]@4:20
//! error[gcc]@4:20
//! error[clang]@4:20
