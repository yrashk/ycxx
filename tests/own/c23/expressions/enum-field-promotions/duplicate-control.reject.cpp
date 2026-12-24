// [stmt.switch]. Both labels convert to zero.
#include "expr.h"
int classify(const Expr *e) {
    switch (e->op) {
    case Low: return 1;
    case 0: return 2; //! error
    default: return 3;
    }
}
