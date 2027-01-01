// N3096 6.7.2.2, 6.7.2.3 and 6.7.8.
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
