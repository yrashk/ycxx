// N3096 6.5.2.2p2. The callback expects an integer.
#include "api.h"
int bad(struct Route *p, int *arg) {
    return (*p->handler)(arg); //! error:26
}
