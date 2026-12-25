// N3220 6.7.11. The empty slots initializer occupies one member.
// FLAGS: -pedantic-errors
#include "packet.h"
int bad(void) {
    struct Packet p = {17, {}, {}, 41, 53}; //! error:40
    return inspect(&p, 1);
}
