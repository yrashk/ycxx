// [expr.eq]. These unrelated object pointers have no composite pointer type.
#include "api.h"
int bad() {
    Chain chain = {};
    return chain.entries[1].next == &chain; //! error
}
