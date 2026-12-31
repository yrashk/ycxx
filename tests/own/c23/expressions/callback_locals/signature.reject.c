// N3096 6.7.10 and 6.5.16.1. A binary function cannot initialize a unary callback.
// FLAGS: -pedantic-errors
#include "api.h"
int combine(int, int);
int bad(int n) {
    Action fn = combine;
    return fn(n);
}
//! error[ycxx]@6:17
//! error[gcc]@6:17
//! error[clang]@6:12
