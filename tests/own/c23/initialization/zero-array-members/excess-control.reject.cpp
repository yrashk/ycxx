// [dcl.init.aggr]. The outer list has one extra clause.
#include "packet.h"
int bad() {
    Packet p = {17, {}, {}, 41, 53}; //! error
    return inspect(&p, 1);
}
