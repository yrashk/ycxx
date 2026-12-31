// N3096 6.5.2.3p2. The controlling operand must select a declared field.
#include "api.h"
int bad(struct Route *p) {
    return p->missing ? 1 : 0;
}
//! error[ycxx]@4:15
//! error[gcc]@4:13
//! error[clang]@4:15
