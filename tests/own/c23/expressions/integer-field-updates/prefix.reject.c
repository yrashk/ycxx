// N3096 6.5.3.1, 6.5.3.2 and 6.5.16. A C prefix update does not yield an lvalue.
#include "api.h"
int bad(struct Counters *p) {
    return &++p->byte == 0;
}
//! error[ycxx]@4:13
//! error[gcc]@4:12
//! error[clang]@4:12
