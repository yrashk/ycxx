// [dcl.init.aggr]. Designators must name direct members.
#include "entry.h"
Entry bad = {.other = 3}; //! error
