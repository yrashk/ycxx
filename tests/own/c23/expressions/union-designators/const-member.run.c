// N3096 6.7.3 and 6.7.10. A designator can initialize a const-qualified member.
// PEER: const-observer.c
// EXIT: 0
#include "const-member.h"

int select_full(int n)
{
    union Sample item = {.full = n};
    return inspect(&item);
}
