// N3096 6.2.4, 6.5.2.5 and 6.7.10. Distinct writable literals retain their values.
// FLAGS: -pedantic-errors
// XFAIL: clang #4913 Clang rejects the C23 storage-class specifier in a compound literal.
// PEER: observer.cpp
// EXIT: 0
#include "provider.h"

int direct(void)
{
    return (static struct Pair){.x = 9}.x;
}
