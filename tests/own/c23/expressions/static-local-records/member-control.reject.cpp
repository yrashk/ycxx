// [dcl.init.aggr]. The designated member must exist.
#include "api.h"
int bad()
{
    static Pair state = {.other = 3}; //! error
    return inspect_first(&state);
}
