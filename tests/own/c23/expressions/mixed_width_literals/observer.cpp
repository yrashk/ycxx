extern "C" {
#include "api.h"
}

static int expected;
static int calls;

extern "C" int compare_meters(Meter *local, Meter *literal) {
    ++calls;
    if (local->tag != static_cast<unsigned char>(expected) || local->total != expected)
        return 1;
    if (local->active != (expected != 0) || local->delta != -37)
        return 2;
    if (local->units != 0 || local->letter != 67)
        return 3;
    if (literal->tag != 19 || literal->total != -73 || literal->active)
        return 4;
    if (literal->delta != 41 || literal->units != static_cast<unsigned short>(expected) ||
        literal->letter != 82)
        return 5;
    return 0;
}

int main() {
    expected = -3;
    if (sample(expected) || calls != 1)
        return 1;
    expected = 0;
    if (sample(expected) || calls != 2)
        return 2;
    expected = 65543;
    if (sample(expected) || calls != 3)
        return 3;
    if (promoted_delta(-291) != -291 || promoted_tag(-1) != static_cast<unsigned char>(-1))
        return 4;
    return truth(0) != 0 || truth(256) != 1 || truth(-47) != 1;
}
