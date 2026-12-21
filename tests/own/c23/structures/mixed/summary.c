// WG14 N3096 6.5.2.1, 6.8.6.4. Return a modified copy by value.
#include "library.h"

struct Block summary(struct Block block, int delta) {
    for (int i = 0; i < LANES; ++i)
        block.lane[i] += delta + i;
    return block;
}
