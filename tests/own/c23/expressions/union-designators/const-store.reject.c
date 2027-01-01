// N3096 6.3.2.1 and 6.5.16. The initialized member is not a modifiable lvalue.
#include "const-member.h"

int bad(int n)
{
    union Sample item = {.full = n};
    item.full = 7; //! error
    return inspect(&item);
}
