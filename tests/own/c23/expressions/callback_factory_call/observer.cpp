extern "C" {
#include "api.h"
}

static int factories;
static int calls;
static int last_index;

extern "C" int increase(int n) {
    ++calls;
    return n + 23;
}

extern "C" int decrease(int n) {
    ++calls;
    return n - 11;
}

extern "C" Operation pick() {
    ++factories;
    return increase;
}

extern "C" Operation choose(int index) {
    ++factories;
    last_index = index;
    return index == 7 ? decrease : increase;
}

int main() {
    if (apply(-4) != 19 || factories != 1 || calls != 1) return 1;
    if (select_apply(7, 32) != 29 || last_index != 7) return 2;
    if (factories != 2 || calls != 2) return 3;
    if (select_apply(3, -8) != 19 || last_index != 3) return 4;
    return factories != 3 || calls != 3;
}
