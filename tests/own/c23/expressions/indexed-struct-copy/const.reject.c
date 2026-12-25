// N3220 6.3.2.1 and 6.5.17.1. The destination element retains const.
#include "item.h"
int invalid(const struct Item *a, const struct Item *b) {
    a[1] = b[0]; //! error:10
    return 0;
}
