// [dcl.init.aggr]. An integer does not implicitly convert to Kind.
#include "packet.h"
int bad() {
    Packet p = {7, {5}, {1, 2}, 9}; //! error
    return inspect(&p, 1);
}
