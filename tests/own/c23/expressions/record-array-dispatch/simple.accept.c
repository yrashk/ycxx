// N3096 6.3.2.1, 6.5.2.2 and 6.5.16.1. No array contents are required.
#include "records.h"
int stage(void) {
    int count = 3;
    Pass a[5], b[3];
    Ticket *p;
    {
        p = choose(count, a, b);
    }
    return 0;
}
int start(void) {
    Badge a[2], b[4];
    Badge *p;
    int count = 1;
    {
        p = reserve(count, a, b);
    }
    return 0;
}
