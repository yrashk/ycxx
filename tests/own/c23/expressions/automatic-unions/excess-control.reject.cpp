// [dcl.init.aggr]. The second initializer is excess even with two members.
#include "api.h"
int excess()
{
    Count item = {19, 23}; //! error
    return inspect_count(&item);
}
