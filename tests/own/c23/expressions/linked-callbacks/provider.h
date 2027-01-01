#include "api.h"

Hook active = initial;
Hook table[3] = {alternate, initial, alternate};
Hook const locked = initial;

int direct(int n)
{
    return active(n);
}

int indexed(int i, int n)
{
    int result = table[i++](n);
    return result + i;
}

int fixed(int n)
{
    return locked(n);
}

int imported(int n)
{
    return remote(n);
}

int shadow(int n)
{
    int value = 0;
    {
        Hook const active = alternate;
        value = active(n);
    }
    return active(value);
}
