// N3220 6.5.3.4. The controlling expression must select an existing member.
#include "expr.h"
int classify(const struct Expr *e) {
    switch (e->absent) {
    case Low: return 1;
    default: break;
    }
    return 2;
}
//! error[ycxx]@4:16
//! error[gcc]@4:14
//! error[clang]@4:16
