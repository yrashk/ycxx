// [basic.stc.static] and [dcl.init.aggr]. Supply the final values in declaration order.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int expose_rows(void) {
    static Row rows[5] = {
        {29, 11, -3},
        {0, 43, 5},
        {13, 0, 17},
        {19, 31, 2}
    };
    return inspect_rows(rows);
}
}
