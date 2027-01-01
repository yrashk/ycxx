// [conv.qual]. The initialized pointer cannot drop const.
#include "api.h"
int bad()
{
    Pair *p = external; //! error
    return p->value;
}
