// N3096 6.8.5 and 6.8.5.3. The header tag covers the body and expires after the loop.
#include "tags.h"
int loop(int n)
{
    for (struct Flag; n > 0; --n) {
        struct Flag *p = 0;
        if (p) return 1;
    }
    return sizeof(union Flag);
}
