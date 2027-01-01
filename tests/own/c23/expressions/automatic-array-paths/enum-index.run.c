// N3096 6.2.1, 6.6 and 6.7.10. Both designator forms use the visible block enumerator.
// PEER: enum-observer.c
// EXIT: 0
#include "api.h"

enum { I = 0 };

int direct(void)
{
    enum { I = 1 };
    struct Row row = {.a[I] = 7};
    return inspect(&row);
}

int nested(void)
{
    enum { I = 2 };
    struct Row row = {.a = {[I] = 7}};
    return inspect(&row);
}
