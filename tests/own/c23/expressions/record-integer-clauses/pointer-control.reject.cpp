// [dcl.init.aggr]. A pointer expression cannot initialize an int.
#include "api.h"
int bad(int *p)
{
    Reading sample = {0, p + 1, 3}; //! error
    return observe(&sample);
}
