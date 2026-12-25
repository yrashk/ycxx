// N3220 6.7.11. The stamp after the empty byte array needs an arithmetic value.
#include "packet.h"
int bad(int *q) {
    struct Packet p = {17, {{}, q}, {}, 41}; //! error:33
    return inspect(&p, 1);
}
