// N3096 6.2.7 and 6.5.2.2p2. Matching member lists do not make different tags compatible.
#include "api.h"
struct Box { int label; };
void seal(struct Box *, int);
void bad(struct Bin *base) {
    struct Bin *chosen;
    chosen = pick_bin(0, base);
    seal(chosen, 19); //! error:10
}
