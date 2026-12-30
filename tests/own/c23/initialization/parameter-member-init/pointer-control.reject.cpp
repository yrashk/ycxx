// [dcl.init.aggr]. The last element requires an integer.
#include "api.h"
int bad(int x, int *y) {
    Frozen r = {x, {}, y}; //! error
    return 0;
}
