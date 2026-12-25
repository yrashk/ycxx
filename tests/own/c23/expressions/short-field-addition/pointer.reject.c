// N3220 6.5.17.3. The right operand must have arithmetic type.
#include "row.h"
int invalid(struct Row *p, int *q) {
    p->delta += q;
    return 0;
}
//! error[ycxx]@4:17
//! error[gcc]@4:14
//! error[clang]@4:14
