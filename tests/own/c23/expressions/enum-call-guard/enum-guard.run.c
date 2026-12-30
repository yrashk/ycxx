// N3096 6.3.1.1, 6.3.1.8, 6.5.2.2 and 6.5.9. N3220 6.3.1.8, 6.5.3.3 and 6.5.10.
// PEER: observer.cpp
// EXIT: 0

#include "signals.h"

int equal_response(int code)
{
    if (fetch_response(code) == ExpectedResponse)
        return 37;
    return 41;
}

int unequal_response(int code)
{
    if (fetch_response(code) != ExpectedResponse)
        return 43;
    return 47;
}
