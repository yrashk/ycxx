// N3096 6.5.2.2p2 and 6.5.16.1. The size parameter must permit writes.
#include "api.h"
Receipt bad(struct Sender *p, const unsigned long n, Action action) {
    return submit(p, 0, &n, 0, 0, action); //! error:25
}
