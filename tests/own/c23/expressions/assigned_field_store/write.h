#include "api.h"

int write_unit(int key, int value) {
    struct Unit *target;
    target = select_unit(key);
    target->serial = value;
    return 31;
}

int clear_detail(int key) {
    struct Unit *target;
    target = select_unit(key);
    do {
        (&target->detail)->level = 0;
    } while (0);
    return 43;
}
