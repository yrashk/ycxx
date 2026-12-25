// N3220 6.2.7 and 6.7.7.2. After completion the split form describes the same record.
#include "links.h"
struct Index {
    int marker;
    const struct Item **slot;
    const struct Item *const head;
    const struct Item *volatile *const tail;
    const struct Item *last;
    int end;
};
