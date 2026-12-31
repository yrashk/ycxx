// N3096 6.5.2.2p2. A pointer cannot supply the final enum argument.
#include "api.h"
Receipt bad(struct Sender *p, unsigned long n, int *action) {
    return submit(p, 0, &n, 0, 0, action); //! error:35
}
