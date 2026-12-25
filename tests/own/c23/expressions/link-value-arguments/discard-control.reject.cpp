// [conv.qual]. A pointer to a const child cannot initialize the mutable parameter.
#include "tree.h"
struct View { const Entry *left; };
int bad(View *node) {
    return observe(node->left, 1); //! error
}
