#include "fields.h"

#define KIND(x) _Generic(x, signed char: 1, unsigned char: 2, short: 3, unsigned short: 4, \
                         int: 5, unsigned int: 6, default: 7)
#define BOTH(x, n) (KIND(x) == n && KIND((x)) == n)

int classify(struct Widths *p) {
    if (!BOTH(p->s3, S3)) return 1;
    if (!BOTH(p->u3, U3)) return 2;
    if (!BOTH(p->s8, S8)) return 3;
    if (!BOTH(p->u8, U8)) return 4;
    if (!BOTH(p->s16, S16)) return 5;
    if (!BOTH(p->u16, U16)) return 6;
    if (!BOTH(p->s32, 5)) return 7;
    if (!BOTH(p->u32, 6)) return 8;
    if (KIND(+p->s3) != 5 || KIND(+p->u3) != 5) return 9;
    if (KIND(+p->s8) != 5 || KIND(+p->u8) != 5) return 10;
    if (KIND(+p->s16) != 5 || KIND(+p->u16) != 5) return 11;
    if (KIND(+p->s32) != 5 || KIND(+p->u32) != 6) return 12;
    return 0;
}

int main(void) {
    // The controlling expressions never load through this null pointer.
    return classify(0);
}
