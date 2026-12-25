#include "slot.h"

int put(struct Slot *p, int i, int x) {
    p[i].delta = x;
    p[i].code = x;
    p[i].mark = Taken;
    return 0;
}
