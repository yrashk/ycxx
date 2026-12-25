// N3096 6.3.1.8, 6.3.2.1, 6.5.2.3 and 6.5.6. Unsigned sums wrap at the promoted width.
// EXIT: 0
#include "entry.h"

int main(void) {
    struct Entry item;
    item.key = -7;
    item.flags = 0xffffffffU;
    item.stamp = 0x100000003UL;
    const struct Entry *p = &item;
    if (item.key + 9 != 2) return 1;
    if (p->flags + 1U != 0U) return 2;
    if (item.stamp + p->flags != 0x200000002UL) return 3;
    return p->key + item.stamp != 0xfffffffcUL;
}
