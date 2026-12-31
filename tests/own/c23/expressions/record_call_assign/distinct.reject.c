// N3096 6.2.7 and 6.5.16.1. The call produces a different structure type.
#include "api.h"
struct Twin { int left; int right; };
int bad(int n) {
    struct Twin value = {3, 7};
    value = split(n);
    return value.left;
}
//! error[ycxx]@6:13
//! error[gcc]@6:13
//! error[clang]@6:11
