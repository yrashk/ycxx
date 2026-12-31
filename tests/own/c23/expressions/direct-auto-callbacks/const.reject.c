// N3096 6.5.16. The const qualifier applies to the pointer.
#include "api.h"
int bad(int n) {
    int (*const op)(int) = increment;
    op = reflect;
    return op(n);
}
//! error[ycxx]@5:5
//! error[gcc]@5:8
//! error[clang]@5:8
