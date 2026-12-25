#include "meter.h"

int active_case(void) {
    struct Meter meter = {idle, 17, 0x80000003U};
    return inspect(&meter, 1);
}

int null_case(void) {
    struct Meter meter = {0, 29, 7U};
    return inspect(&meter, 2);
}

int empty_case(void) {
    struct Meter meter = {};
    return inspect(&meter, 3);
}
