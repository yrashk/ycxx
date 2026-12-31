// N3096 6.5.1.1 and 6.5.3.2. The unevaluated operand must still be valid.
#include "fields.h"
int bad(struct Widths *p) {
    return _Generic(&p->s16, default: 1);
}
//! error[ycxx]@4:25
//! error[gcc]@4:21
//! error[clang]@4:21
