extern "C" {
#include "api.h"
}

static int checks;
static int cleanups;
static int finishes;
static bool failed;

extern "C" Status check(int value, Action action) {
    static const int expected[] = {-9, 12, 2, 1, 0, -4};
    if (checks >= 6 || value != expected[checks] ||
        action != (checks < 2 ? Open : Poll)) {
        failed = true;
        return Fault;
    }
    ++checks;
    return value > 0 ? Ready : Fault;
}

extern "C" void cleanup(int value) {
    if (value != -9 || checks != 1 || finishes != 0)
        failed = true;
    ++cleanups;
}

extern "C" int finish(int value) {
    if (cleanups != 1)
        failed = true;
    ++finishes;
    return value + 40;
}

int main() {
    if (start(-9) != 31 || failed || checks != 1 || finishes != 1)
        return 1;
    if (start(12) != 52 || failed || checks != 2 || finishes != 2)
        return 2;
    if (drain(2) != 40 || failed || checks != 5 || finishes != 3)
        return 3;
    if (drain(-4) != 36 || failed || checks != 6 || finishes != 4)
        return 4;
    return cleanups != 1;
}
