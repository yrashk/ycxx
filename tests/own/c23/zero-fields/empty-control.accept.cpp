// [dcl.init.aggr]. Empty subaggregates occupy one initializer clause each.
#include "batch.h"
Batch blank = {};
Batch positional = {19, {}, {}, {}, 0x800000001UL};
