// [dcl.enum] and [dcl.typedef].
// EXIT: 0
#include "api.h"

int main(void)
{
    if (echo(Denied) != -3) return 1;
    return echo(Ready) != 11;
}

enum Answer echo(Reply value)
{
    return value;
}
