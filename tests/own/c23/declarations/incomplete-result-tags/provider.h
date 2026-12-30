#include "opaque.h"

struct Block { int lane[2]; };

struct Block summary(Packet block, int delta) {
    block.lane[1] += delta;
    return block;
}
