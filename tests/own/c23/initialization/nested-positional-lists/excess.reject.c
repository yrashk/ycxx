// N3220 6.7.11. There is only one positional initializer for the union.
// FLAGS: -pedantic-errors
#include "packet.h"
int bad(void) {
    struct Packet p = {Ready, {5, 6}, {1, 2}, 9}; //! error:35
    return inspect(&p, 1);
}
