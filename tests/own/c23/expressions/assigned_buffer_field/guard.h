#include "api.h"

int null_left(unsigned long length) {
    struct Buffer r;
    prepare(&r, length);
    if ((void *)0 == (r.data = (unsigned char *)allocate(r.length)))
        return inspect(&r, 17);
    return inspect(&r, 23);
}

int null_right(unsigned long length) {
    struct Buffer r;
    prepare(&r, length);
    if ((r.data = (unsigned char *)allocate(r.length)) != 0)
        return inspect(&r, 31);
    return inspect(&r, 43);
}
