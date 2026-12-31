// [dcl.init.aggr] and [class.union.anon]. Initialize the named bounds and the first union member.
#include "control.h"

Range revised = {13, {19, 23}, 29};
Range sparse = {0, {0, 31}, 0};
Choice restored = {47, {59}, 0};

int main()
{
    if (revised.code != 13 || revised.tail != 29) return 1;
    if (revised.bounds.low != 19 || revised.bounds.high != 23) return 2;
    if (sparse.bounds.low != 0 || sparse.bounds.high != 31) return 3;
    return restored.code != 47 || restored.value != 59 || restored.tail != 0;
}
