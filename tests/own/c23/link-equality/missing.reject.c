// N3096 6.5.2.3. Equality still requires a declared member.
#include "node.h"
int check(void) {
    struct Node a;
    return a.missing == &a;
}
//! error[ycxx]@5:14
//! error[gcc]@5:13
//! error[clang]@5:14
