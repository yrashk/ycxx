#include "fields.h"

int classify(struct Bits *p)
{
    if (_Generic(p->b, const unsigned char: 1, default: 0)) return 1;
    if (_Generic(p->b, volatile unsigned char: 1, default: 0)) return 2;
    if (_Generic(p->b, unsigned char: 1, default: 0) != BYTE_MATCH) return 3;
    if (_Generic(p->b, const unsigned char: 1, unsigned char: 2, default: 0) != 2 * BYTE_MATCH) return 4;
    return 0;
}
