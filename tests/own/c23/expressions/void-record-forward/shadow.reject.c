// N3096 6.2.1 and 6.5.2.2p2. The inner declaration hides the assigned pointer.
#include "api.h"
void bad(struct Bin *base) {
    struct Bin *chosen;
    chosen = pick_bin(0, base);
    {
        int chosen = 7;
        stamp(chosen, 23); //! error:15
    }
}
