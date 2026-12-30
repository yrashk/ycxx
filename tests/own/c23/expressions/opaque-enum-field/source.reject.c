// N3096 6.5.2.3p2. The cast operand must be valid before the conversion.
#include "api.h"
int bad(struct Handle *h) {
    if (((Channel *)h->missing)->phase == Ready)
        return 1;
    return 0;
}
//! error[ycxx]@4:24
//! error[gcc]@4:22
//! error[clang]@4:24
