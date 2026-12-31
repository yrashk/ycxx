extern "C" {
#include "api.h"
}

static int calls;
static int choices;
static int last;
static Mode selected = Slow;

extern "C" Status run(int x) {
    ++calls;
    last = x;
    return x < 0 ? Bad : Good;
}

extern "C" Status choose(int x, Mode mode) {
    ++choices;
    last = x;
    selected = mode;
    return x == 16 ? Good : Bad;
}

int main() {
    if (both(0, 21) != 0 || calls)
        return 1;
    if (both(-7, 4) != 1 || calls != 1 || last != 4)
        return 2;
    if (both(3, -5) != 0 || calls != 2 || last != -5)
        return 3;
    if (either(-2, -9) != 1 || calls != 2 || last != -5)
        return 4;
    if (either(0, -13) != 0 || calls != 3 || last != -13)
        return 5;
    if (either(0, 8) != 1 || calls != 4 || last != 8)
        return 6;
    if (mixed(0, 12) != 0 || choices || selected != Slow)
        return 7;
    if (mixed(1, 16) != 1 || choices != 1 || last != 16 || selected != Fast)
        return 8;
    if (mixed(1, 11) != 0 || choices != 2 || last != 11 || selected != Fast)
        return 9;
    return calls != 4;
}
