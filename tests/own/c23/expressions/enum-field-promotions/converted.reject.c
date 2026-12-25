// N3220 6.8.5.3. Both labels convert to UINT_MAX after unary promotion.
#include "expr.h"
int classify(const struct Expr *e) {
    switch (+e->op) {
    case -1: return 1;
    case 0xffffffffU: return 2;
    default: return 3;
    }
}
//! error[ycxx]@6:5
//! error[gcc]@6:5
//! error[clang]@6:10
