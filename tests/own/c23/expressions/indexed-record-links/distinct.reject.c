// N3096 6.2.7 and 6.5.9. The enclosing structure has a different tag from the target.
#include "api.h"
int bad(void) {
    struct Chain chain = {};
    return chain.entries[1].next == &chain;
}
//! error@5:34
