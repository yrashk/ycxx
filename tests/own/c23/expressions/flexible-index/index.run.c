// N3096 6.5.2.1, 6.5.2.3, 6.5.16.1 and 6.7.2.1p20.
// PEER: observer.c
// EXIT: 0
#include "tape.h"

int read_word(const struct Tape *p, int i)
{
    return p->data[i];
}

int write_word(struct Tape *p, int i, int value)
{
    p->data[i++] = value;
    return i;
}

int read_byte(const struct Bytes *p, int i)
{
    return p->raw[i];
}

int write_byte(struct Bytes *p, int i, int value)
{
    p->raw[i++] = value;
    return i;
}
