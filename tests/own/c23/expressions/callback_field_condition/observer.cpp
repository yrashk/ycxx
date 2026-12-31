extern "C" {
#include "api.h"
}

static int failures;
static int direct;
static int indirect;

extern "C" void missing_handler() {
    ++failures;
}

extern "C" int fallback(int value) {
    ++direct;
    return value - 7;
}

extern "C" int twice(int value) {
    ++indirect;
    return value * 2;
}

int main() {
    Route route{13, nullptr};
    if (available(&route) != 23) return 1;
    check_handler(&route);
    if (failures != 1 || direct || indirect) return 2;
    if (dispatch(&route, 11) != 4 || direct != 1 || indirect) return 3;
    route.handler = twice;
    check_handler(&route);
    if (available(&route) != 17 || failures != 1 || direct != 1 || indirect) return 4;
    if (dispatch(&route, -5) != -10 || indirect != 1 || direct != 1) return 5;
    return route.tag != 13 || route.handler != twice;
}
