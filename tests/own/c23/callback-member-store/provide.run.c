// PEER: install.run.c
// PEER: observer.c
// EXIT: 0

#include "records.h"

int default_alloc(const unsigned char *bytes, int count, int scale)
{
    return bytes[0] + count * 31 + scale;
}
