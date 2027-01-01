// [dcl.init.aggr] and [conv.ptr]. A distinct class cannot initialize the link.
#include "api.h"
struct Other { int tag; };
int bad(Other *source)
{
    Link link = {0, source}; //! error
    return link.tag;
}
