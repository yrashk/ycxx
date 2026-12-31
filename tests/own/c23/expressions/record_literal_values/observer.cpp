extern "C" {
#include "api.h"
}

static int calls;
static int expected;

extern "C" int accept_change(Change item) {
    ++calls;
    if (item.base != expected || item.delta != -17)
        return 0;
    return item.base + item.delta;
}

int main() {
    expected = 67;
    if (submit_change(expected) != 50 || calls != 1)
        return 1;
    expected = -31;
    if (submit_change(expected) != -48 || calls != 2)
        return 2;
    if (apply_change(13) != 20 || apply_change(-16) != -9)
        return 3;
    return calls != 2;
}
