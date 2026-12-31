#include "api.h"

int update(Alias *item, int n)
{
    item->first = n;
    return item->first;
}

int peek(const union Token *item)
{
    return item->second;
}

int read_first(union Token item)
{
    return item.first;
}

int read_second(Alias item)
{
    return item.second;
}

int relay(Alias item)
{
    return observe(item);
}
