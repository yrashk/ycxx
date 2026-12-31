// N3096 6.5.16.1 and 6.7.2.1p20, N3220 6.5.17.2 and 6.7.3.2.
// PEER: observer.c
// EXIT: 0
#include "packet.h"

int copy_packet(struct Packet *dst, const struct Packet *src)
{
    *dst = *src;
    return 0;
}
