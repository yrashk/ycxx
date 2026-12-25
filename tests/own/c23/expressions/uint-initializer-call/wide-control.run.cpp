// [basic.scope.pdecl], [conv.integral] and [expr.xor]. Widen after computing the unsigned word.
#include "wide.run.c"

int main()
{
    return wide() != 0xfffffffaUL;
}
