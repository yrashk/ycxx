// N3096 6.2.1. The block containing the pointer declaration has ended.
#include "api.h"
void bad(struct Bin *base) {
    {
        struct Bin *chosen;
        chosen = pick_bin(0, base);
    }
    stamp(chosen, 29); //! error:11
}
