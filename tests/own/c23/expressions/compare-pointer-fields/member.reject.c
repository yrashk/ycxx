// N3096 6.5.2.3p2. The right operand must name a member.
#include "api.h"
int bad(struct Range *p) {
    return p->cursor < p->limit;
}
//! error[ycxx]@4:27
//! error[gcc]@4:25
//! error[clang]@4:27
