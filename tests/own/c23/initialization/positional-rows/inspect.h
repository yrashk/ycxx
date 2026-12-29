#include "row.h"

static int visits;

int inspect(struct Row *a, struct Row *b) {
    ++visits;
    if (a[0].key != 4 || a[0].id != 7 || a[1].key != -3 || a[1].id != 11) return 1;
    if (a[2].key || a[2].id || a[3].key != 4 || a[3].id != 13) return 2;
    if (b[0].key != -5 || b[0].id || b[1].key != 7 || b[1].id != 23) return 3;
    if (b[2].key != 9 || b[2].id || b[3].key || b[3].id || b[4].key || b[4].id) return 4;
    a[3].id = 53;
    b[4].key = -41;
    return 0;
}
