// N3096 6.2.1 and 6.8.5.2. The loop body's declaration is out of scope in its test.
#include "api.h"
int bad(int key) {
    do {
        struct Plan *p;
        p = lookup(key);
    } while (p->enabled); //! error:14
    return 0;
}
