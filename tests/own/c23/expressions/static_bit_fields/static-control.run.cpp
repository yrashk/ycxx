// [basic.stc.static], [class.bit] and [dcl.init.aggr]. Use the final field values.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

Stamp ordered{11, -248, 199, -41};
Stamp revised{2, -501, 219, 0};
Stamp blank{};

int expose_stamps() {
    static Stamp rows[4] = {
        {27, -711, 195, 53},
        {0, -1, 17, -29},
        {6, 324, 0, 0}
    };
    return inspect_stamps(rows);
}
}
