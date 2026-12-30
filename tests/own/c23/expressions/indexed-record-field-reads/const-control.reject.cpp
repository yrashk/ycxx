// [expr.ref] and [class.copy.assign]. A const row cannot be assigned to.
#include "api.h"
int bad(const Chain *chain, Node *src) {
    chain->entries[1] = src[0]; //! error
    return 0;
}
