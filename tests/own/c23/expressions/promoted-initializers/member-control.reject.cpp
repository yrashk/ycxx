// [dcl.init.aggr]. A named structure child does not promote its members.
#include "control.h"
Point bad = {.x = 5}; //! error
