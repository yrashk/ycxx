// [conv.array] and [conv.qual]. Conversion preserves const.
#include "buffer.h"
int *bad(Buffer *p)
{
    return p->frozen; //! error
}
