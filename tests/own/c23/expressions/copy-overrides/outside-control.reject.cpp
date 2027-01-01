// [dcl.init.aggr]. Use a third positional initializer because C++ lacks array designators.
#include "pair.h"
int bad()
{
    P source = {11, 13};
    P rows[2] = {source, source, source}; //! error
    return rows[0].x;
}
