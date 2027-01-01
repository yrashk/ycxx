// N3096 6.5.2.1, 6.5.2.4 and 6.5.16.1. Convert the integer and evaluate the index once.
// PEER: observer.c
// EXIT: 0
#include "packet.h"

int put(struct Packet *p, int i)
{
    p->d[i++] = 42;
    return i;
}
