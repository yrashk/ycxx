#include "api.h"

static int calls;

int inspect(struct Slot *fixed, Bucket *inferred, Bucket *selected, Bin *empty) {
    if (selected != &inferred[calls]) return 1;
    if (fixed[0].code != 3 || fixed[0].count != -7) return 2;
    if (fixed[1].code != 11 || fixed[1].count) return 3;
    if (fixed[2].code || fixed[2].count || fixed[3].code || fixed[3].count) return 4;
    if (inferred[0].code != -13 || inferred[0].count != 17) return 5;
    if (inferred[1].code || inferred[1].count) return 6;
    if (inferred[2].code != 19 || inferred[2].count != 23) return 7;
    if (empty[0].code || empty[0].count || empty[1].code || empty[1].count) return 8;
    fixed[3].count = 29;
    selected->code = -31;
    empty[1].count = 37;
    ++calls;
    return 0;
}
