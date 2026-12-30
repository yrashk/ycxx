// N3096 6.5.2.2p2 and 6.5.16.1. The local pointer retains its pointee qualification.
#include "api.h"
void bad(struct Bin *base) {
    const struct Bin *chosen;
    chosen = pick_bin(0, base);
    stamp(chosen, 17); //! error:11
}
