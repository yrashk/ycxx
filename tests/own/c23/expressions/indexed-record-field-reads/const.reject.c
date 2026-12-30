// N3096 6.3.2.1, 6.5.2.3 and 6.5.16. The enclosing const reaches the selected row.
#include "api.h"
int bad(const struct Chain *chain, struct Node *src) {
    chain->entries[1] = src[0]; //! error:23
    return 0;
}
