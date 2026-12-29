// [dcl.init.aggr]. The first row already fills the array.
#include "row.h"
int bad() {
    Row rows[1] = {{}, {1, 2}}; //! error
    return 0;
}
