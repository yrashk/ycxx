// N3096 6.5.2.2p2. The field's prototype requires one argument.
#include "api.h"
int bad(struct Route *p) {
    return (*p->handler)();
}
//! error[ycxx]@4:26
//! error[gcc]@4:13
//! error[clang]@4:26
