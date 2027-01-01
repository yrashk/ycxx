// [dcl.init.aggr]. Each explicit brace pair belongs to a single aggregate.
#include "api.h"
Packet bad = {0, {1, 2, 3, 4}, 5}; //! error
