// N3220 6.8.5.3. Both labels have the same value after conversion.
#include "expr.h"
int classify(const struct Expr *e) {
    switch (e->op) {
    case Low: return 1;
    case 0U: return 2;
    default: return 3;
    }
}
//! error[ycxx]@6:5
//! error[gcc]@6:5
//! error[clang]@6:10
