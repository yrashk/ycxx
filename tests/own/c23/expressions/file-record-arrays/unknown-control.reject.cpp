// [dcl.init.aggr]. The second row has no member named z.
#include "pair.h"
P rows[2] = {{}, {.z = 7}}; //! error
