// N3096 6.7.6.2. The block constant hides the positive file-scope bound.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p) {
    enum { Width = 0 };
    int (*op)(int a[Width]) = inc;
    return op(p);
}
//! error[ycxx]@6:21
//! error[gcc]@6:19
//! error[clang]@6:21
