// [dcl.init.aggr]. Two values cannot initialize one union.
#include "api.h"
Count bad = {43, 47}; //! error
