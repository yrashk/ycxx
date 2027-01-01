// [dcl.type.elab]. The visible class is not a union.
#include "outer.h"
int bad()
{
    union Packet *p = nullptr; //! error
    return 0;
}
