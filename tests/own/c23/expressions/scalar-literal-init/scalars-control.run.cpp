// [dcl.init] and [dcl.init.aggr]. Name each aggregate and read its selected member.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int sequence(int n)
{
    int a = n++;
    Pair pair = {0, n++};
    int b = {pair.y};
    a = a + 3;
    return a * 100 + b * 10 + n;
}

int branch(int n)
{
    if (n) {
        unsigned char byte = static_cast<unsigned char>(n);
        Pair pair = {n++, 5};
        int saved = pair.y;
        return byte + saved + n;
    }
    return n;
}

int omitted(int n)
{
    int result = 0;
    {
        int a = 0;
        Pair pair = {n++, 0};
        int b = pair.y;
        result = a + b + n;
    }
    return result;
}
}
