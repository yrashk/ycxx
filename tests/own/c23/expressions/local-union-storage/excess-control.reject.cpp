// [dcl.init.aggr]. A union has only one active member.
#include "api.h"
int bad()
{
    static Slot state = {43, 47}; //! error
    return inspect_count(&state);
}
