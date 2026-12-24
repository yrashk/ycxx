// N3220 6.2.7 and 6.5.3.3. The link points to a different structure.
#include "tree.h"
struct Other { int key; };
struct Parent { struct Other *left; };
int bad(struct Parent *node) {
    return observe(node->left, 1);
}
//! error[ycxx]@6:20
//! error[gcc]@6:24
//! error[clang]@6:20
