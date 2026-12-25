// N3096 6.5.3.1, 6.5.3.2 and 6.5.16. The prefix result is not an lvalue in C.
#include "machine.h"
int bad(struct Machine *m) {
    return &++m->runs == 0;
}
//! error[ycxx]@4:13
//! error[gcc]@4:12
//! error[clang]@4:12
