// N3096 6.3.2.1, 6.5.2.3 and 6.5.8. Each comparison uses the field's signedness.
// EXIT: 0
#include "entry.h"

int order(const struct Entry *a, const struct Entry *b) {
    if (a->key < b->key) return 1;
    if (a->flags < b->flags) return 2;
    return a->stamp < b->stamp;
}

int main(void) {
    struct Entry a, b;
    a.key = -3;
    b.key = 4;
    a.flags = 0x80000000U;
    b.flags = 7U;
    a.stamp = 0x100000000UL;
    b.stamp = 5UL;
    if (order(&a, &b) != 1) return 1;
    if (order(&b, &a) != 2) return 2;
    a.key = 4;
    if (order(&a, &b) != 0) return 3;
    b.flags = 0x80000000U;
    return order(&b, &a) != 1;
}
