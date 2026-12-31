extern "C" {
#include "api.h"
}

static int calls;
static int probes;
static int last;

extern "C" int check(int value) {
    ++calls;
    last = value;
    return value - 5;
}

extern "C" int probe(int value) {
    ++probes;
    last = value;
    return value - 12;
}

int main() {
    if (allow(nullptr, 8) != 17 || calls)
        return 1;
    if (allow(check, 5) != 17 || calls != 1 || last != 5)
        return 2;
    if (allow(check, -6) != 23 || calls != 2 || last != -6)
        return 3;
    if (fallback(check, 9) != 41 || probes || calls != 2)
        return 4;
    if (fallback(nullptr, 12) != 41 || probes != 1 || last != 12)
        return 5;
    if (fallback(nullptr, 4) != 31 || probes != 2 || last != 4)
        return 6;
    return calls != 2;
}
