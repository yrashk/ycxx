// N3096 6.5.2.2, 6.7.2.2, 6.7.6.3 and 6.8.6.4.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

Reading echo(enum Level value)
{
    return value;
}

int widen(enum Level value)
{
    return value;
}

int via_peer(Reading value)
{
    return mirror(value);
}
