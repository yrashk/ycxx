// N3096 6.5.2.3p2. Only the enclosing Handle has a number member.
#include "api.h"
int bad(struct Handle *h) {
    if (((Channel *)h->link)->number == Ready)
        return 1;
    return 0;
}
//! error[ycxx]@4:31
//! error[gcc]@4:29
//! error[clang]@4:31
