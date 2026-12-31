extern "C" {
#include "api.h"
}

static Unit first{7, {11, 13}, 17};
static Unit second{19, {23, 29}, 37};
static int calls;
static int last;

extern "C" Unit *select_unit(int key) {
    ++calls;
    last = key;
    return key == 1 ? &first : &second;
}

int main() {
    if (write_unit(1, -41) != 31 || calls != 1 || last != 1) return 1;
    if (first.serial != -41 || second.serial != 19) return 2;
    if (clear_detail(2) != 43 || calls != 2 || last != 2) return 3;
    if (first.detail.level != 13 || second.detail.level != 0) return 4;
    if (first.detail.guard != 11 || second.detail.guard != 23) return 5;
    return first.tail != 17 || second.tail != 37 || first.serial != -41 || second.serial != 19;
}
