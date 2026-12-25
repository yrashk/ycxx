// N3220 6.2.1, 6.5.17.2 and 6.7.11. Ready denotes the pointer parameter.
#include "packet.h"
int bad(int *Ready) {
    struct Packet p = {Ready, {5}, {1, 2}, 9}; //! error:24
    return inspect(&p, 1);
}
