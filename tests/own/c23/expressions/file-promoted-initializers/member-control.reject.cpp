// [dcl.init.aggr]. A direct designator cannot name a member inside the named bounds.
#include "control.h"
Range bad = {.high = 3}; //! error
