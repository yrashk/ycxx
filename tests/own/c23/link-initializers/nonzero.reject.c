// N3096 6.3.2.3 and 6.5.16.1. A nonzero integer constant is not a null pointer constant.
#include "node.h"
int check(void) {
    struct Node *p = 1;
    return p == 0;
}
//! error[ycxx]@4:22
//! error[gcc]@4:22
//! error[clang]@4:18
