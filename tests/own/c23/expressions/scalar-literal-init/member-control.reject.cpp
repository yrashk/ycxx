// [expr.ref]. List initialization does not provide an absent member.
#include "api.h"
int bad(int n)
{
    int value = {Pair{n, 7}.missing}; //! error
    return value;
}
