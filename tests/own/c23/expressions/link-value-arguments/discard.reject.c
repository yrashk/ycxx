// N3220 6.3.2.3, 6.5.3.3 and 6.5.17.2. The child itself is const.
#include "tree.h"
struct View { const Entry *left; };
int bad(struct View *node) {
    return observe(node->left, 1);
}
//! error[ycxx]@5:20
//! error[gcc]@5:24
//! error[clang]@5:20
