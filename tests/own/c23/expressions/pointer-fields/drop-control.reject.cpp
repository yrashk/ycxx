// [dcl.init.aggr] and [conv.qual]. The first field requires a writable pointer.
#include "api.h"
int bad(const int *source)
{
    Node node = {source}; //! error
    return node.count;
}
