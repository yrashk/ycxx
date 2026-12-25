// N3220 6.5.3.2. The second pointer is not an integer index.
#include "node.h"
int bad(struct Node *p) {
    return &p[p] != p;
}
//! error[ycxx]@4:15
//! error[gcc]@4:14
//! error[clang]@4:14
