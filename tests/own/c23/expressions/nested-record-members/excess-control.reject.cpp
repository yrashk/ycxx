// [dcl.init.aggr]. The first subobject has only two fields.
#include "api.h"
Box bad = {{11, 13, 17}, {19}}; //! error
