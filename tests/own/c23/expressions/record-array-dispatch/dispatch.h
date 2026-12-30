#include "records.h"

int dispatch(int n) {
    int count = n;
    struct Ticket source[4];
    Pass scratch[3];
    Ticket *selected;
    source[0].id = 17;
    {
        Pass scratch[2];
        scratch[0].id = 29;
        selected = choose(count, source, scratch);
        if (check(selected, &source[0], &scratch[0])) return 1;
        if (scratch[1].cost != 43) return 2;
    }
    return sizeof scratch != 3 * sizeof(Ticket);
}

int issue(int n) {
    int count = n;
    Badge a[2], b[3];
    Badge *slot;
    {
        slot = reserve(count, a, b);
    }
    return verify(slot, a, b);
}
